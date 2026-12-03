#include "tts_sapi.hpp"

#include <windows.h>
#include <sapi.h>

#include <chrono>

namespace narr {

namespace {

// As vozes modernas que o Windows instala ("Configurações > Fala") ficam no catálogo OneCore,
// que o SAPI também consegue usar se a gente enumerar essa categoria explicitamente.
constexpr const wchar_t* kCategories[] = {
    L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices",
    L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices",
};

template <class T>
struct Com {
  T* p = nullptr;
  ~Com() {
    if (p) p->Release();
  }
  T** put() { return &p; }
  T* operator->() const { return p; }
  explicit operator bool() const { return p != nullptr; }
};

std::string lcidToTag(const std::wstring& lcidHex) {
  // "416" ou "416;816" -> primeiro código
  const auto first = lcidHex.substr(0, lcidHex.find(L';'));
  LCID lcid = static_cast<LCID>(wcstoul(first.c_str(), nullptr, 16));
  wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
  if (lcid && LCIDToLocaleName(lcid, name, LOCALE_NAME_MAX_LENGTH, 0) > 0) return narrow(name);
  return narrow(first);
}

std::vector<VoiceInfo> enumerateVoices() {
  std::vector<VoiceInfo> out;
  for (const wchar_t* cat : kCategories) {
    Com<ISpObjectTokenCategory> category;
    if (FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_ISpObjectTokenCategory,
                                reinterpret_cast<void**>(category.put()))))
      continue;
    if (FAILED(category->SetId(cat, FALSE))) continue;
    Com<IEnumSpObjectTokens> tokens;
    if (FAILED(category->EnumTokens(nullptr, nullptr, tokens.put()))) continue;
    ULONG count = 0;
    tokens->GetCount(&count);
    for (ULONG i = 0; i < count; ++i) {
      Com<ISpObjectToken> token;
      if (FAILED(tokens->Item(i, token.put()))) continue;
      VoiceInfo v;
      LPWSTR s = nullptr;
      if (SUCCEEDED(token->GetId(&s))) {
        v.tokenId = s;
        CoTaskMemFree(s);
      }
      if (SUCCEEDED(token->GetStringValue(nullptr, &s))) {
        v.name = narrow(s);
        CoTaskMemFree(s);
      }
      Com<ISpDataKey> attrs;
      if (SUCCEEDED(token->OpenKey(L"Attributes", attrs.put())) &&
          SUCCEEDED(attrs->GetStringValue(L"Language", &s))) {
        v.language = lcidToTag(s);
        CoTaskMemFree(s);
      }
      bool dup = false;  // a mesma voz pode aparecer nos dois catálogos
      for (auto& o : out) dup = dup || o.name == v.name;
      if (!v.tokenId.empty() && !dup) out.push_back(std::move(v));
    }
  }
  return out;
}

bool setVoice(ISpVoice* voice, const std::wstring& tokenId) {
  if (tokenId.empty()) return SUCCEEDED(voice->SetVoice(nullptr));
  Com<ISpObjectToken> token;
  if (FAILED(CoCreateInstance(CLSID_SpObjectToken, nullptr, CLSCTX_ALL, IID_ISpObjectToken,
                              reinterpret_cast<void**>(token.put()))))
    return false;
  if (FAILED(token->SetId(nullptr, tokenId.c_str(), FALSE))) return false;
  return SUCCEEDED(voice->SetVoice(token.p));
}

}  // namespace

std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
  return w;
}

std::string narrow(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
  return s;
}

SapiTts::SapiTts() {
  thread_ = std::thread([this] { run(); });
  std::unique_lock lock(m_);
  cv_.wait_for(lock, std::chrono::seconds(5), [this] { return ready_; });
}

SapiTts::~SapiTts() {
  {
    std::lock_guard lock(m_);
    quit_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void SapiTts::speak(uint64_t id, const std::string& text, const std::wstring& voice, int rate, int volume) {
  {
    std::lock_guard lock(m_);
    cmds_.push_back({Cmd::Speak, id, widen(text), voice, rate, volume});
  }
  cv_.notify_all();
}

void SapiTts::stop() {
  {
    std::lock_guard lock(m_);
    cmds_.push_back({Cmd::Stop});
  }
  cv_.notify_all();
}

std::vector<VoiceInfo> SapiTts::voices() {
  std::lock_guard lock(m_);
  return voices_;
}

std::string SapiTts::error() const {
  std::lock_guard lock(m_);
  return error_;
}

void SapiTts::run() {
  const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  Com<ISpVoice> voice;
  HRESULT hr = CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice,
                                reinterpret_cast<void**>(voice.put()));
  {
    std::lock_guard lock(m_);
    if (FAILED(hr)) error_ = "Não foi possível iniciar o SAPI (voz do Windows).";
    else voices_ = enumerateVoices();
    ready_ = true;
  }
  cv_.notify_all();

  uint64_t currentId = 0;
  std::wstring currentVoice = L"\x1";  // força SetVoice na primeira fala
  while (true) {
    Cmd cmd{Cmd::Stop};
    bool have = false;
    {
      std::unique_lock lock(m_);
      cv_.wait_for(lock, std::chrono::milliseconds(50), [this] { return quit_ || !cmds_.empty(); });
      if (quit_) break;
      if (!cmds_.empty()) {
        cmd = std::move(cmds_.front());
        cmds_.pop_front();
        have = true;
      }
    }
    if (!voice) continue;
    if (have) {
      if (cmd.kind == Cmd::Stop) {
        voice->Speak(nullptr, SPF_PURGEBEFORESPEAK | SPF_ASYNC, nullptr);
        currentId = 0;
      } else {
        if (cmd.voice != currentVoice) {
          if (!setVoice(voice.p, cmd.voice)) setVoice(voice.p, L"");
          currentVoice = cmd.voice;
        }
        voice->SetRate(cmd.rate);
        voice->SetVolume(static_cast<USHORT>(cmd.volume));
        voice->Speak(cmd.text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, nullptr);
        currentId = cmd.id;
      }
    }
    // WaitUntilDone(0) considera a fila inteira: S_OK só quando não resta nada para falar.
    if (currentId != 0 && voice->WaitUntilDone(0) == S_OK) {
      lastCompleted_ = currentId;
      currentId = 0;
    }
    speaking_ = currentId != 0;
  }
  if (voice) {
    voice->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
    voice.p->Release();
    voice.p = nullptr;
  }
  if (SUCCEEDED(co)) CoUninitialize();
}

}  // namespace narr
