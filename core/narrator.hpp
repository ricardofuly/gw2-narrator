#pragma once
// Máquina de estados da narração: decide o que falar e quando, a partir do contexto do jogo.
// Não fala nada sozinha: devolve ações (Speak/Stop) para o motor de voz executar.
#include <cstdint>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/content.hpp"

namespace narr {

enum class State { Idle, Playing, Gap, Paused };
const char* stateName(State s);

struct Inputs {
  double now = 0;        // segundos, relógio monotônico
  uint32_t mapId = 0;
  bool gameplay = true;  // falso em loading/cutscene/tela de personagem
  bool inCombat = false;
  bool mapOpen = false;
  double x = 0, y = 0;   // posição em coordenadas de continente
  uint64_t lastCompleted = 0;  // id da última fala que o motor de voz terminou
};

struct Config {
  bool enabled = true;
  bool idleEnabled = true;
  double resumeDelaySec = 5;      // tempo livre de combate antes de falar
  double dropAfterPauseSec = 120; // pausa maior que isso descarta o trecho
  double gapBetweenLinesSec = 0.7;
};

struct Action {
  enum Kind { Speak, Stop } kind;
  uint64_t id = 0;
  std::string role;
  std::string text;
  uint32_t mapId = 0;       // para achar o áudio gravado: <mapId>/<segmentId>_<lineIndex>
  std::string segmentId;
  size_t lineIndex = 0;
};

class Narrator {
 public:
  explicit Narrator(const Content* content) : content_(content) {}

  std::vector<Action> update(const Inputs& in, const Config& cfg);

  // Pula o trecho atual (conta como ouvido).
  std::vector<Action> skip(double now);
  // Para tudo e esquece a fila (ex.: ao desativar).
  std::vector<Action> reset();

  State state() const { return state_; }
  const Line* currentLine() const;
  const Segment* currentSegment() const { return current_; }
  uint32_t mapId() const { return mapId_; }
  size_t queued() const { return queue_.size(); }

  // Trechos "once" já ouvidos, como "mapId/segmentId" (persistidos pelo plugin).
  std::set<std::string>& heard() { return heard_; }

 private:
  void onMapChange(const Inputs& in, std::vector<Action>& out);
  void evaluateTriggers(const Inputs& in, const Config& cfg);
  bool done(const Segment& s) const;
  bool queuedOrCurrent(const Segment& s) const;
  void enqueue(const Segment& s, bool front);
  void finishCurrent(double now);
  Action speakCurrent();
  std::string key(const Segment& s) const;

  const Content* content_;
  State state_ = State::Idle;
  uint32_t mapId_ = 0;
  double visitStart_ = 0;
  double lastBlocked_ = -1e9;
  double lastNarrationEnd_ = 0;
  double pausedAt_ = 0;
  double gapUntil_ = 0;
  const Segment* current_ = nullptr;
  size_t lineIdx_ = 0;
  uint64_t nextId_ = 1;
  uint64_t speakingId_ = 0;
  std::deque<const Segment*> queue_;
  std::set<std::string> visitPlayed_;
  std::set<int> insideSectors_;
  std::set<std::string> heard_;
};

}  // namespace narr
