#pragma once
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "core/content.hpp"
#include "core/narrator.hpp"
#include "core/subtitles.hpp"
#include "nexus/Nexus.h"
#include "audio_player.hpp"
#include "tts_sapi.hpp"

namespace narr {

struct Settings {
  bool enabled = true;
  bool subtitles = true;
  bool idleEnabled = true;
  bool windowOpen = true;
  bool useRecorded = true;  // toca os áudios gravados; sem arquivo, cai na voz do Windows
  float subtitleScale = 1.0f;     // tamanho da legenda
  float subtitlePos = 0.80f;      // altura da base da legenda (fração da tela)
  bool subtitleBackground = false;
  bool subtitleSpeaker = true;    // mostra quem fala, com cor por raça
  int volume = 100;   // 0..100
  int rate = 0;       // -10..10
  float resumeDelaySec = 5;
  std::string voiceNarrator;    // tokenId (UTF-8); vazio = automática (primeira pt-BR)
  std::string voiceCharacters;  // vazio = mesma do narrador
};

class App {
 public:
  explicit App(AddonAPI_t* api);
  ~App();

  void render();
  void renderOptions();
  void toggleWindow();
  void toggleEnabled();
  void skip();

 private:
  double now() const;
  void tick();
  void apply(const std::vector<Action>& actions);
  void loadContent();
  void loadSettings();
  void saveSettings();
  void saveHeard();
  void drawSettings();
  void drawSubtitles();
  std::wstring voiceFor(const std::string& role) const;
  std::string voiceLabel(const std::string& tokenId) const;
  void log(ELogLevel level, const std::string& msg);

  AddonAPI_t* api_;
  std::filesystem::path dir_;
  std::mutex m_;
  Content content_;
  Narrator narrator_{&content_};
  SapiTts tts_;
  AudioPlayer player_;
  std::filesystem::path recordedFile(uint32_t mapId, const std::string& segmentId, size_t line) const;
  const char* lastSource_ = "";

  // elenco de vozes gravadas (de voices.json), agrupado por voz
  struct CastVoice {
    std::string label;   // "Thalita"
    std::string engine;  // "edge", "piper", "kokoro"
    std::vector<std::string> roles;
    // fala de exemplo com áudio gravado, para o botão "Ouvir"
    uint32_t sampleMap = 0;
    std::string sampleSegment, sampleText, sampleRole;
    size_t sampleLine = 0;
  };
  std::vector<CastVoice> cast_;
  size_t recordedCount_ = 0;
  void loadCast();
  void playSample(const CastVoice& v);

  // estado da legenda na tela
  struct Subtitle {
    uint64_t id = 0;        // fala que está tocando (0 = nenhuma)
    bool recorded = false;  // progresso vem do player; senão, estimado pelo tempo
    bool preview = false;   // teste de voz: some sozinho no fim do tempo estimado
    double start = 0;
    double estimatedSec = 1;
    std::string role;
    std::vector<SubtitleChunk> chunks;
    size_t shown = static_cast<size_t>(-1);
    double shownAt = 0;
    double fadeOutAt = -1;
    std::string text;       // bloco na tela (continua durante o fade-out)
    std::string textRole;
  } sub_;
  void startSubtitle(uint64_t id, const std::string& role, const std::string& text, bool recorded, bool preview);
  std::vector<VoiceInfo> voices_;
  Settings settings_;
  std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
  std::string contentStatus_;
  std::string autoVoice_;  // tokenId escolhido automaticamente
  uint32_t lastMap_ = 0;
  bool lastCombat_ = false;
  bool lastGameplay_ = false;
  bool heardDirty_ = false;
  size_t heardCount_ = 0;
};

}  // namespace narr
