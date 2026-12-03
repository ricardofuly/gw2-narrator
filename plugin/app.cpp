#include "app.hpp"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "imgui.h"
#include "mumble/Mumble.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace narr {

namespace {

constexpr const char* kChannel = "GW2 Narrador";
constexpr const char* kLanguage = "pt-BR";
constexpr const char* kSample =
    "Bem-vindo a Tyria. Eu serei a sua voz enquanto você explora este mundo.";

std::string readFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void writeFile(const fs::path& p, const std::string& s) {
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f << s;
}

}  // namespace

App::App(AddonAPI_t* api) : api_(api) {
  const char* d = api->Paths_GetAddonDirectory("GW2Narrador");
  dir_ = fs::path(reinterpret_cast<const char8_t*>(d ? d : "GW2Narrador"));
  std::error_code ec;
  fs::create_directories(dir_, ec);
  loadSettings();
  loadContent();
  loadCast();
  voices_ = tts_.voices();
  for (const auto& v : voices_)
    if (v.language.rfind("pt", 0) == 0) {
      autoVoice_ = narrow(v.tokenId);
      break;
    }
  log(LOGL_INFO, std::to_string(voices_.size()) + " vozes encontradas; automática: " +
                     (autoVoice_.empty() ? "padrão do sistema (sem voz pt-BR)" : voiceLabel(autoVoice_)));
  if (!tts_.error().empty()) log(LOGL_WARNING, tts_.error());
}

App::~App() {
  std::lock_guard lock(m_);
  tts_.stop();
  player_.stop();
  saveSettings();
  saveHeard();
}

double App::now() const {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
}

void App::log(ELogLevel level, const std::string& msg) {
  if (api_ && api_->Log) api_->Log(level, kChannel, msg.c_str());
}

void App::loadContent() {
  narrator_.reset();
  auto heard = narrator_.heard();
  if (heard.empty()) {
    try {
      const json j = json::parse(readFile(dir_ / "state.json"));
      for (const auto& h : j.value("heard", json::array())) heard.insert(h.get<std::string>());
    } catch (...) {
    }
  }
  content_ = Content{};
  int ok = 0, bad = 0;
  const fs::path scripts = dir_ / "scripts" / kLanguage;
  std::error_code ec;
  for (auto& e : fs::directory_iterator(scripts, ec)) {
    if (e.path().extension() != ".json") continue;
    MapScript m;
    std::string err;
    if (parseMapScript(readFile(e.path()), m, err)) {
      content_.maps[m.mapId] = std::move(m);
      ++ok;
    } else {
      ++bad;
      log(LOGL_WARNING, "Roteiro inválido " + e.path().filename().string() + ": " + err);
    }
  }
  std::string err;
  if (!parseSectors(readFile(dir_ / "sectors.json"), content_.sectors, err))
    log(LOGL_WARNING, "sectors.json inválido ou ausente: " + err);
  narrator_ = Narrator(&content_);
  narrator_.heard() = std::move(heard);
  heardCount_ = narrator_.heard().size();
  contentStatus_ = std::to_string(ok) + " mapas com roteiro, " + std::to_string(content_.sectors.size()) +
                   " com setores" + (bad ? ", " + std::to_string(bad) + " com erro" : "");
  if (ec) contentStatus_ = "Pasta de roteiros não encontrada: " + scripts.string();
  log(LOGL_INFO, contentStatus_);
}

void App::loadCast() {
  cast_.clear();
  try {
    const json j = json::parse(readFile(dir_ / "voices.json"));
    for (const auto& [role, cfg] : j.at("roles").items()) {
      const std::string label = cfg.value("label", cfg.value("voice", role));
      auto it = std::find_if(cast_.begin(), cast_.end(), [&](const CastVoice& v) { return v.label == label; });
      if (it == cast_.end()) {
        cast_.push_back({label, cfg.value("engine", "")});
        it = cast_.end() - 1;
      }
      it->roles.push_back(role);
    }
  } catch (...) {
  }
  // narradora primeiro; depois na ordem do arquivo
  std::stable_partition(cast_.begin(), cast_.end(), [](const CastVoice& v) {
    return std::find(v.roles.begin(), v.roles.end(), "narrador") != v.roles.end();
  });

  // uma fala de exemplo com áudio para cada voz (de preferência em Queensdale)
  std::error_code ec;
  for (auto& v : cast_) {
    for (uint32_t pass = 0; pass < 2 && v.sampleSegment.empty(); ++pass) {
      for (const auto& [mapId, script] : content_.maps) {
        if ((pass == 0) != (mapId == 15)) continue;
        for (const auto& seg : script.segments)
          for (size_t i = 0; i < seg.lines.size() && v.sampleSegment.empty(); ++i) {
            const auto& line = seg.lines[i];
            if (std::find(v.roles.begin(), v.roles.end(), line.role) == v.roles.end()) continue;
            if (!fs::exists(recordedFile(mapId, seg.id, i), ec)) continue;
            v.sampleMap = mapId;
            v.sampleSegment = seg.id;
            v.sampleLine = i;
            v.sampleText = line.text;
            v.sampleRole = line.role;
          }
        if (!v.sampleSegment.empty()) break;
      }
    }
  }
  recordedCount_ = 0;
  for (auto& e : fs::recursive_directory_iterator(dir_ / "audio", ec))
    if (e.path().extension() == ".mp3") ++recordedCount_;
}

void App::playSample(const CastVoice& v) {
  if (v.sampleSegment.empty()) return;
  player_.play(0, recordedFile(v.sampleMap, v.sampleSegment, v.sampleLine), settings_.volume);
  startSubtitle(0, v.sampleRole, v.sampleText, false, true);
}

void App::loadSettings() {
  try {
    const json j = json::parse(readFile(dir_ / "settings.json"));
    settings_.enabled = j.value("enabled", settings_.enabled);
    settings_.subtitles = j.value("subtitles", settings_.subtitles);
    settings_.idleEnabled = j.value("idleEnabled", settings_.idleEnabled);
    settings_.windowOpen = j.value("windowOpen", settings_.windowOpen);
    settings_.useRecorded = j.value("useRecorded", settings_.useRecorded);
    settings_.subtitleScale = std::clamp(j.value("subtitleScale", settings_.subtitleScale), 0.7f, 1.8f);
    settings_.subtitlePos = std::clamp(j.value("subtitlePos", settings_.subtitlePos), 0.5f, 0.95f);
    settings_.subtitleBackground = j.value("subtitleBackground", settings_.subtitleBackground);
    settings_.subtitleSpeaker = j.value("subtitleSpeaker", settings_.subtitleSpeaker);
    settings_.volume = std::clamp(j.value("volume", settings_.volume), 0, 100);
    settings_.rate = std::clamp(j.value("rate", settings_.rate), -10, 10);
    settings_.resumeDelaySec = j.value("resumeDelaySec", settings_.resumeDelaySec);
    settings_.voiceNarrator = j.value("voiceNarrator", "");
    settings_.voiceCharacters = j.value("voiceCharacters", "");
  } catch (...) {
  }
}

void App::saveSettings() {
  json j{{"enabled", settings_.enabled},
         {"subtitles", settings_.subtitles},
         {"idleEnabled", settings_.idleEnabled},
         {"windowOpen", settings_.windowOpen},
         {"useRecorded", settings_.useRecorded},
         {"subtitleScale", settings_.subtitleScale},
         {"subtitlePos", settings_.subtitlePos},
         {"subtitleBackground", settings_.subtitleBackground},
         {"subtitleSpeaker", settings_.subtitleSpeaker},
         {"volume", settings_.volume},
         {"rate", settings_.rate},
         {"resumeDelaySec", settings_.resumeDelaySec},
         {"voiceNarrator", settings_.voiceNarrator},
         {"voiceCharacters", settings_.voiceCharacters}};
  writeFile(dir_ / "settings.json", j.dump(2));
}

void App::saveHeard() {
  json j{{"heard", narrator_.heard()}};
  writeFile(dir_ / "state.json", j.dump(2));
  heardDirty_ = false;
}

std::wstring App::voiceFor(const std::string& role) const {
  const std::string& narratorVoice = settings_.voiceNarrator.empty() ? autoVoice_ : settings_.voiceNarrator;
  if (role != "narrador" && !settings_.voiceCharacters.empty()) return widen(settings_.voiceCharacters);
  return widen(narratorVoice);
}

std::string App::voiceLabel(const std::string& tokenId) const {
  for (const auto& v : voices_)
    if (narrow(v.tokenId) == tokenId) return v.name + " (" + v.language + ")";
  return tokenId.empty() ? "Padrão do sistema" : "Voz não encontrada";
}

fs::path App::recordedFile(uint32_t mapId, const std::string& segmentId, size_t line) const {
  return dir_ / "audio" / std::to_string(mapId) / (segmentId + "_" + std::to_string(line) + ".mp3");
}

void App::startSubtitle(uint64_t id, const std::string& role, const std::string& text, bool recorded, bool preview) {
  sub_.id = id;
  sub_.role = role;
  sub_.recorded = recorded;
  sub_.preview = preview;
  sub_.start = now();
  sub_.estimatedSec = std::max(1.5, utf8Length(text) / 14.0);  // ~14 caracteres por segundo de fala
  sub_.chunks = splitSubtitle(text, 90);
  sub_.shown = static_cast<size_t>(-1);
  sub_.fadeOutAt = -1;
}

void App::apply(const std::vector<Action>& actions) {
  for (const auto& a : actions) {
    if (a.kind == Action::Stop) {
      tts_.stop();
      player_.stop();
      sub_.id = 0;  // a legenda na tela some com fade
      sub_.preview = false;
      continue;
    }
    std::error_code ec;
    const fs::path file = recordedFile(a.mapId, a.segmentId, a.lineIndex);
    const bool recorded = settings_.useRecorded && player_.ok() && fs::exists(file, ec);
    if (recorded) {
      player_.play(a.id, file, settings_.volume);
      lastSource_ = "gravada";
    } else {
      tts_.speak(a.id, a.text, voiceFor(a.role), settings_.rate, settings_.volume);
      lastSource_ = "voz do Windows";
    }
    startSubtitle(a.id, a.role, a.text, recorded, false);
  }
}

void App::tick() {
  Inputs in;
  in.now = now();
  in.lastCompleted = std::max(tts_.lastCompleted(), player_.lastCompleted());
  const auto* mumble = static_cast<const Mumble::Data*>(api_->DataLink_Get(DL_MUMBLE_LINK));
  const auto* nexus = static_cast<const NexusLinkData_t*>(api_->DataLink_Get(DL_NEXUS_LINK));
  if (mumble) {
    in.mapId = mumble->Context.IsCompetitive ? 0 : mumble->Context.MapID;
    in.inCombat = mumble->Context.IsInCombat;
    in.mapOpen = mumble->Context.IsMapOpen;
    in.x = mumble->Context.Compass.PlayerPosition.X;
    in.y = mumble->Context.Compass.PlayerPosition.Y;
  }
  in.gameplay = nexus ? nexus->IsGameplay : true;

  Config cfg;
  cfg.enabled = settings_.enabled;
  cfg.idleEnabled = settings_.idleEnabled;
  cfg.resumeDelaySec = settings_.resumeDelaySec;
  apply(narrator_.update(in, cfg));

  if (in.mapId != lastMap_) {
    auto it = content_.maps.find(in.mapId);
    log(LOGL_DEBUG, "Mapa " + std::to_string(in.mapId) +
                        (it != content_.maps.end() ? " (" + it->second.name + ")" : " (sem roteiro)"));
    lastMap_ = in.mapId;
  }
  if (narrator_.heard().size() != heardCount_) {
    heardCount_ = narrator_.heard().size();
    saveHeard();
  }
  lastCombat_ = in.inCombat;
  lastGameplay_ = in.gameplay;
}

void App::render() {
  std::lock_guard lock(m_);
  tick();
  drawSubtitles();
  if (!settings_.windowOpen) return;
  ImGui::SetNextWindowSize(ImVec2(460, 0), ImGuiCond_FirstUseEver);
  if (ImGui::Begin("GW2 Narrador", &settings_.windowOpen)) drawSettings();
  ImGui::End();
  if (!settings_.windowOpen) saveSettings();
}

void App::renderOptions() {
  std::lock_guard lock(m_);
  drawSettings();
}

namespace {

const char* roleLabel(const std::string& role) {
  if (role == "humano") return "Humano";
  if (role == "charr") return "Charr";
  if (role == "norn") return "Norn";
  if (role == "asura") return "Asura";
  if (role == "sylvari") return "Sylvari";
  if (role == "antigo") return "Ancião";
  if (role == "crianca") return "Criança";
  return "";
}

ImU32 roleColor(const std::string& role, int a) {
  if (role == "charr") return IM_COL32(232, 128, 84, a);
  if (role == "norn") return IM_COL32(140, 196, 236, a);
  if (role == "asura") return IM_COL32(196, 154, 236, a);
  if (role == "sylvari") return IM_COL32(146, 214, 150, a);
  if (role == "antigo") return IM_COL32(216, 200, 168, a);
  if (role == "crianca") return IM_COL32(242, 168, 196, a);
  return IM_COL32(236, 198, 110, a);  // humano e outros
}

// Texto com contorno escuro e sombra, legível sobre qualquer cenário.
void outlined(ImDrawList* dl, ImFont* font, float size, ImVec2 p, const char* b, const char* e, float alpha) {
  const float o = std::max(1.0f, size / 16.0f);
  const ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(120 * alpha));
  const ImU32 edge = IM_COL32(0, 0, 0, static_cast<int>(220 * alpha));
  dl->AddText(font, size, ImVec2(p.x + o * 1.6f, p.y + o * 1.6f), shadow, b, e);
  for (int dx = -1; dx <= 1; ++dx)
    for (int dy = -1; dy <= 1; ++dy)
      if (dx || dy) dl->AddText(font, size, ImVec2(p.x + dx * o, p.y + dy * o), edge, b, e);
}

}  // namespace

void App::drawSubtitles() {
  if (!settings_.subtitles) return;
  const double t = now();

  // 1. qual bloco mostrar agora
  const bool active = sub_.id != 0 ? narrator_.state() == State::Playing
                                   : sub_.preview && t - sub_.start < sub_.estimatedSec;
  if (active && !sub_.chunks.empty()) {
    double progress = (t - sub_.start) / sub_.estimatedSec;
    if (sub_.recorded) {
      const auto pr = player_.progress();
      progress = pr.id == sub_.id && pr.total > 0 ? pr.played / pr.total : 0.0;
    }
    const size_t idx = chunkAt(sub_.chunks, progress);
    if (idx != sub_.shown) {
      sub_.shown = idx;
      sub_.shownAt = t;
      sub_.text = sub_.chunks[idx].text;
      sub_.textRole = sub_.role;
    }
    sub_.fadeOutAt = -1;
  } else if (!sub_.text.empty() && sub_.fadeOutAt < 0) {
    sub_.fadeOutAt = t;
  }
  if (sub_.text.empty()) return;

  // 2. transparência: entra em 0,15 s, sai em 0,35 s
  float alpha = static_cast<float>(std::min(1.0, (t - sub_.shownAt) / 0.15));
  if (sub_.fadeOutAt >= 0) {
    alpha = std::min(alpha, static_cast<float>(1.0 - (t - sub_.fadeOutAt) / 0.35));
    if (alpha <= 0) {
      sub_.text.clear();
      sub_.shown = static_cast<size_t>(-1);
      return;
    }
  }

  // 3. layout: centralizado, quebrado em linhas, ancorado pela base
  const ImGuiIO& io = ImGui::GetIO();
  const auto* nexus = static_cast<const NexusLinkData_t*>(api_->DataLink_Get(DL_NEXUS_LINK));
  ImFont* font = ImGui::GetFont();
  if (nexus && nexus->FontBig) font = static_cast<ImFont*>(nexus->FontBig);
  else if (nexus && nexus->FontUI) font = static_cast<ImFont*>(nexus->FontUI);
  const float size = io.DisplaySize.y * 0.026f * settings_.subtitleScale;
  const float maxW = io.DisplaySize.x * 0.56f;

  const char* label = settings_.subtitleSpeaker ? roleLabel(sub_.textRole) : "";
  const std::string prefix = *label ? std::string(label) + ": " : "";
  const std::string full = prefix + sub_.text;
  struct LineSpan {
    const char* b;
    const char* e;
    float w;
  };
  std::vector<LineSpan> lines;
  const char* s = full.c_str();
  const char* end = s + full.size();
  while (s < end) {
    while (s < end && *s == ' ') ++s;
    if (s >= end) break;
    const char* e = font->CalcWordWrapPositionA(size / font->FontSize, s, end, maxW);
    if (e == s) e = s + 1;  // palavra maior que a largura: força avanço
    const char* trimmed = e;
    while (trimmed > s && trimmed[-1] == ' ') --trimmed;
    lines.push_back({s, trimmed, font->CalcTextSizeA(size, FLT_MAX, 0, s, trimmed).x});
    s = e;
  }
  if (lines.empty()) return;

  const float lineH = size * 1.2f;
  const float y0 = io.DisplaySize.y * settings_.subtitlePos - lineH * lines.size();
  ImDrawList* dl = ImGui::GetForegroundDrawList();

  if (settings_.subtitleBackground) {
    float widest = 0;
    for (const auto& l : lines) widest = std::max(widest, l.w);
    const float pad = size * 0.5f;
    dl->AddRectFilled(ImVec2((io.DisplaySize.x - widest) * 0.5f - pad, y0 - pad * 0.6f),
                      ImVec2((io.DisplaySize.x + widest) * 0.5f + pad, y0 + lineH * lines.size() + pad * 0.4f),
                      IM_COL32(0, 0, 0, static_cast<int>(130 * alpha)), size * 0.3f);
  }

  const ImU32 white = IM_COL32(246, 241, 230, static_cast<int>(255 * alpha));
  for (size_t i = 0; i < lines.size(); ++i) {
    const auto& l = lines[i];
    ImVec2 p((io.DisplaySize.x - l.w) * 0.5f, y0 + lineH * static_cast<float>(i));
    outlined(dl, font, size, p, l.b, l.e, alpha);
    // nome de quem fala, colorido, no começo da primeira linha
    const char* body = l.b;
    if (i == 0 && !prefix.empty() && static_cast<size_t>(l.e - l.b) >= prefix.size()) {
      const char* nameEnd = l.b + prefix.size();
      dl->AddText(font, size, p, roleColor(sub_.textRole, static_cast<int>(255 * alpha)), l.b, nameEnd);
      p.x += font->CalcTextSizeA(size, FLT_MAX, 0, l.b, nameEnd).x;
      body = nameEnd;
    }
    dl->AddText(font, size, p, white, body, l.e);
  }
}

void App::drawSettings() {
  bool changed = false;
  if (ImGui::Checkbox("Narração ativada", &settings_.enabled)) changed = true;
  ImGui::SameLine();
  if (ImGui::Checkbox("Legendas", &settings_.subtitles)) changed = true;
  ImGui::SameLine();
  if (ImGui::Checkbox("Trechos ao ficar parado", &settings_.idleEnabled)) changed = true;

  if (ImGui::SliderInt("Volume", &settings_.volume, 0, 100)) changed = true;
  if (ImGui::SliderFloat("Espera após combate (s)", &settings_.resumeDelaySec, 0.0f, 30.0f, "%.0f")) changed = true;

  // ---- elenco de vozes gravadas ----
  ImGui::Spacing();
  if (ImGui::CollapsingHeader("Vozes", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (ImGui::Checkbox("Usar vozes gravadas", &settings_.useRecorded)) changed = true;
    ImGui::SameLine();
    ImGui::TextDisabled("(%zu falas gravadas)", recordedCount_);
    const bool recordedOn = settings_.useRecorded && recordedCount_ > 0 && player_.ok();
    if (cast_.empty() || recordedCount_ == 0) {
      ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1), "Nenhum áudio gravado encontrado: usando a voz reserva do Windows.");
    } else {
      auto engineName = [](const std::string& e) {
        return e == "edge" ? "Microsoft Edge" : e == "piper" ? "Piper" : e == "kokoro" ? "Kokoro" : e.c_str();
      };
      auto roleName = [](const std::string& r) -> std::string {
        if (r == "narrador") return "narradora";
        if (r == "antigo") return "ancião";
        if (r == "crianca") return "criança";
        return r;
      };
      if (ImGui::BeginTable("##elenco", 3, ImGuiTableFlags_SizingStretchProp)) {
        for (size_t i = 0; i < cast_.size(); ++i) {
          const auto& v = cast_[i];
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::PushStyleColor(ImGuiCol_Text, recordedOn ? ImVec4(0.95f, 0.85f, 0.6f, 1) : ImVec4(0.6f, 0.6f, 0.6f, 1));
          ImGui::TextUnformatted(v.label.c_str());
          ImGui::PopStyleColor();
          ImGui::TableNextColumn();
          std::string roles;
          for (const auto& r : v.roles) roles += (roles.empty() ? "" : ", ") + roleName(r);
          ImGui::TextDisabled("%s · %s", roles.c_str(), engineName(v.engine));
          ImGui::TableNextColumn();
          ImGui::PushID(static_cast<int>(i));
          if (v.sampleSegment.empty() || narrator_.state() != State::Idle || !player_.ok()) {
            ImGui::TextDisabled("Ouvir");
          } else if (ImGui::SmallButton("Ouvir")) {
            playSample(v);
          }
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      if (!recordedOn) ImGui::TextDisabled("Vozes gravadas desligadas: tudo sai pela voz reserva do Windows.");
    }
  }

  // ---- voz reserva do Windows ----
  if (ImGui::CollapsingHeader("Voz reserva (Windows)")) {
    ImGui::TextDisabled("Usada só em falas que não têm áudio gravado.");
    auto voiceCombo = [&](const char* label, std::string& value, const char* emptyLabel) {
    const std::string preview = value.empty() ? emptyLabel : voiceLabel(value);
    if (ImGui::BeginCombo(label, preview.c_str())) {
      if (ImGui::Selectable(emptyLabel, value.empty())) {
        value.clear();
        changed = true;
      }
      for (const auto& v : voices_) {
        const std::string id = narrow(v.tokenId);
        const std::string name = v.name + " (" + v.language + ")";
        if (ImGui::Selectable(name.c_str(), value == id)) {
          value = id;
          changed = true;
        }
      }
      ImGui::EndCombo();
    }
  };
    const std::string autoLabel =
        "Automática: " + (autoVoice_.empty() ? std::string("padrão do sistema") : voiceLabel(autoVoice_));
    voiceCombo("Narradora", settings_.voiceNarrator, autoLabel.c_str());
    voiceCombo("Personagens", settings_.voiceCharacters, "Mesma da narradora");
    if (ImGui::SliderInt("Velocidade", &settings_.rate, -5, 5)) changed = true;
    if (autoVoice_.empty() && settings_.voiceNarrator.empty())
      ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1),
                         "Nenhuma voz pt-BR do Windows instalada (Configurações > Hora e idioma > Fala).");
  }

  if (ImGui::CollapsingHeader("Legendas")) {
    if (ImGui::SliderFloat("Tamanho", &settings_.subtitleScale, 0.7f, 1.8f, "%.1fx")) changed = true;
    if (ImGui::SliderFloat("Altura na tela", &settings_.subtitlePos, 0.5f, 0.95f, "%.2f")) changed = true;
    if (ImGui::Checkbox("Mostrar quem fala", &settings_.subtitleSpeaker)) changed = true;
    ImGui::SameLine();
    if (ImGui::Checkbox("Fundo atrás do texto", &settings_.subtitleBackground)) changed = true;
  }

  ImGui::Spacing();
  const bool busy = narrator_.state() != State::Idle;
  const bool recordedOn = settings_.useRecorded && recordedCount_ > 0 && player_.ok() && !cast_.empty();
  if (ImGui::Button("Testar narração") && !busy) {
    if (recordedOn) {
      playSample(cast_.front());
    } else {
      tts_.speak(0, kSample, voiceFor("narrador"), settings_.rate, settings_.volume);
      startSubtitle(0, "narrador", kSample, false, true);
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Pular trecho")) apply(narrator_.skip(now()));
  ImGui::SameLine();
  if (ImGui::Button("Recarregar roteiros")) {
    tts_.stop();
    player_.stop();
    loadContent();
    loadCast();
  }
  ImGui::SameLine();
  if (ImGui::Button("Esquecer ouvidos")) {
    narrator_.heard().clear();
    saveHeard();
  }

  ImGui::Separator();
  const uint32_t map = narrator_.mapId();
  auto it = content_.maps.find(map);
  ImGui::Text("Mapa: %u %s", map, it != content_.maps.end() ? it->second.name.c_str() : "(sem roteiro)");
  ImGui::Text("Estado: %s%s%s   Na fila: %zu", stateName(narrator_.state()), lastCombat_ ? " · em combate" : "",
              lastGameplay_ ? "" : " · fora do jogo", narrator_.queued());
  if (const Segment* s = narrator_.currentSegment()) ImGui::Text("Trecho: %s (%s)", s->id.c_str(), lastSource_);
  if (!player_.error().empty()) ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1), "%s", player_.error().c_str());
  if (const Line* l = narrator_.currentLine()) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", l->text.c_str());
    ImGui::PopTextWrapPos();
  }
  ImGui::TextDisabled("%s · %zu trechos únicos já ouvidos", contentStatus_.c_str(), narrator_.heard().size());
  if (changed) saveSettings();
}

void App::toggleWindow() {
  std::lock_guard lock(m_);
  settings_.windowOpen = !settings_.windowOpen;
  saveSettings();
}

void App::toggleEnabled() {
  std::lock_guard lock(m_);
  settings_.enabled = !settings_.enabled;
  saveSettings();
}

void App::skip() {
  std::lock_guard lock(m_);
  apply(narrator_.skip(now()));
}

}  // namespace narr
