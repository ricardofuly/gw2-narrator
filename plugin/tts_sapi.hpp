#pragma once
// Motor de voz usando as vozes do Windows (SAPI desktop + OneCore), numa thread própria.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace narr {

struct VoiceInfo {
  std::wstring tokenId;   // id completo do registro, usado para escolher a voz
  std::string name;       // nome amigável (UTF-8)
  std::string language;   // ex.: "pt-BR", "en-US", ou o código LCID cru
};

class SapiTts {
 public:
  SapiTts();
  ~SapiTts();

  // Fala o texto (UTF-8) com a voz indicada (tokenId vazio = voz padrão). Interrompe o que estiver falando.
  void speak(uint64_t id, const std::string& text, const std::wstring& voice, int rate, int volume);
  void stop();
  // id da última fala que terminou naturalmente
  uint64_t lastCompleted() const { return lastCompleted_.load(); }
  bool speaking() const { return speaking_.load(); }

  std::vector<VoiceInfo> voices();  // lista capturada na inicialização da thread
  std::string error() const;

 private:
  struct Cmd {
    enum Kind { Speak, Stop } kind;
    uint64_t id = 0;
    std::wstring text, voice;
    int rate = 0, volume = 100;
  };
  void run();

  std::thread thread_;
  mutable std::mutex m_;
  std::condition_variable cv_;
  std::deque<Cmd> cmds_;
  bool quit_ = false;
  bool ready_ = false;
  std::vector<VoiceInfo> voices_;
  std::string error_;
  std::atomic<uint64_t> lastCompleted_{0};
  std::atomic<bool> speaking_{false};
};

std::wstring widen(const std::string& s);
std::string narrow(const std::wstring& s);

}  // namespace narr
