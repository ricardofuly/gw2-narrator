// Testa o player fora do jogo: toca um MP3, mede quanto durou e confere a interrupção.
// Uso: narr_playerprobe <arquivo.mp3> [volume 0-100]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "audio_player.hpp"

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const int volume = argc > 2 ? std::atoi(argv[2]) : 0;
  narr::AudioPlayer p;
  if (!p.ok()) {
    std::printf("ERRO: %s\n", p.error().c_str());
    return 1;
  }
  const auto t0 = std::chrono::steady_clock::now();
  p.play(1, argv[1], volume);
  std::this_thread::sleep_for(std::chrono::milliseconds(1500));
  const auto pr = p.progress();
  std::printf("progresso em 1,5 s: id=%llu tocado=%.2f s de %.2f s\n", static_cast<unsigned long long>(pr.id),
              pr.played, pr.total);
  while (p.lastCompleted() < 1) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(60)) {
      std::printf("FALHA: não terminou\n");
      return 1;
    }
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("tocou em %.2f s %s\n", secs, p.error().c_str());

  p.play(2, argv[1], volume);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  p.stop();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  std::printf("interrompido: lastCompleted=%llu (esperado 1)\n", static_cast<unsigned long long>(p.lastCompleted()));
  return p.lastCompleted() == 1 && secs > 1.0 ? 0 : 1;
}
