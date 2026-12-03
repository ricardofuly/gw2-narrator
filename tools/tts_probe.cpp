// Testa o motor de voz fora do jogo: lista vozes e confere a detecção de fim de fala.
// Uso: narr_ttsprobe [--silent]
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

#include "tts_sapi.hpp"

int main(int argc, char** argv) {
  const bool silent = argc > 1 && std::strcmp(argv[1], "--silent") == 0;
  narr::SapiTts tts;
  if (!tts.error().empty()) std::printf("ERRO: %s\n", tts.error().c_str());
  for (const auto& v : tts.voices()) std::printf("voz: %s [%s]\n", v.name.c_str(), v.language.c_str());

  const auto t0 = std::chrono::steady_clock::now();
  tts.speak(1, "Teste da narração.", L"", 0, silent ? 0 : 60);
  while (tts.lastCompleted() < 1) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(15)) {
      std::printf("FALHA: fala 1 nunca terminou\n");
      return 1;
    }
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("fala 1 terminou em %.2f s\n", secs);

  tts.speak(2, "Esta fala vai ser interrompida no meio, bem no meio mesmo.", L"", 0, silent ? 0 : 60);
  std::this_thread::sleep_for(std::chrono::milliseconds(400));
  tts.stop();
  std::this_thread::sleep_for(std::chrono::milliseconds(800));
  std::printf("fala 2 interrompida: lastCompleted=%llu (esperado 1)\n",
              static_cast<unsigned long long>(tts.lastCompleted()));
  return tts.lastCompleted() == 1 && secs > 0.3 ? 0 : 1;
}
