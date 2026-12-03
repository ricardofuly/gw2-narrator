#pragma once
// Toca os arquivos de narração gravados (MP3/WAV), numa thread própria.
// Decodifica com Media Foundation e toca com XAudio2, ambos do Windows.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace narr {

class AudioPlayer {
 public:
  AudioPlayer();
  ~AudioPlayer();

  // Toca o arquivo, interrompendo o anterior. id 0 = não rastreado (ex.: teste de voz).
  void play(uint64_t id, const std::filesystem::path& file, int volume);
  void stop();
  uint64_t lastCompleted() const { return lastCompleted_.load(); }

  struct Progress {
    uint64_t id = 0;     // fala tocando agora (0 = nenhuma)
    double played = 0;   // segundos já tocados
    double total = 0;    // duração da fala
  };
  Progress progress() const;
  bool ok() const { return ok_.load(); }
  std::string error() const;

 private:
  struct Cmd {
    enum Kind { Play, Stop } kind;
    uint64_t id = 0;
    std::filesystem::path file;
    int volume = 100;
  };
  void run();

  std::thread thread_;
  mutable std::mutex m_;
  std::condition_variable cv_;
  std::deque<Cmd> cmds_;
  bool quit_ = false;
  bool ready_ = false;
  std::string error_;
  Progress progress_;
  std::atomic<uint64_t> lastCompleted_{0};
  std::atomic<bool> ok_{false};
};

}  // namespace narr
