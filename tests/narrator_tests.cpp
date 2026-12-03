#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/content.hpp"
#include "core/narrator.hpp"

using namespace narr;

namespace {

Content makeContent() {
  Content c;
  MapScript m;
  m.mapId = 15;
  Segment intro{"intro", TriggerType::MapEnter, 20, 0, 0, false, {{"narrador", "a"}, {"narrador", "b"}}};
  Segment sec{"sec", TriggerType::Sector, 0, 0, 7, true, {{"humano", "s"}}};
  Segment idle{"idle", TriggerType::Idle, 0, 180, 0, false, {{"narrador", "i"}}};
  m.segments = {intro, sec, idle};
  c.maps[15] = m;
  c.sectors[15][7] = {{100, 100}, {200, 100}, {200, 200}, {100, 200}};
  return c;
}

struct Sim {
  Content content = makeContent();
  Narrator n{&content};
  Config cfg;
  Inputs in;
  std::vector<Action> last;
  Sim() {
    in.mapId = 15;
    in.x = in.y = 0;
  }
  std::vector<Action> step(double t) {
    in.now = t;
    last = n.update(in, cfg);
    return last;
  }
  // termina a fala atual no motor de voz
  void finishSpeech() {
    for (auto& a : last)
      if (a.kind == Action::Speak) in.lastCompleted = a.id;
  }
};

bool spoke(const std::vector<Action>& a, const std::string& text) {
  for (auto& x : a)
    if (x.kind == Action::Speak && x.text == text) return true;
  return false;
}
bool stopped(const std::vector<Action>& a) {
  for (auto& x : a)
    if (x.kind == Action::Stop) return true;
  return false;
}

}  // namespace

TEST_CASE("intro toca depois do atraso e fala as linhas em ordem") {
  Sim s;
  CHECK(s.step(0).empty());
  CHECK(s.step(19).empty());
  CHECK(spoke(s.step(20), "a"));
  s.finishSpeech();
  CHECK(s.step(21).empty());
  CHECK(s.n.state() == State::Gap);
  CHECK(spoke(s.step(22), "b"));
  s.finishSpeech();
  s.step(23);
  CHECK(s.n.state() == State::Idle);
}

TEST_CASE("combate interrompe e retoma a mesma frase depois do atraso") {
  Sim s;
  s.step(0);
  CHECK(spoke(s.step(20), "a"));
  s.in.inCombat = true;
  CHECK(stopped(s.step(21)));
  CHECK(s.n.state() == State::Paused);
  s.in.inCombat = false;
  CHECK(s.step(25).empty());  // menos de 5 s fora de combate
  CHECK(spoke(s.step(26.5), "a"));
}

TEST_CASE("pausa longa descarta o trecho sem marcar como ouvido") {
  Sim s;
  s.step(0);
  s.step(20);
  s.in.inCombat = true;
  s.step(21);
  s.step(200);
  CHECK(s.n.state() == State::Idle);
  s.in.inCombat = false;
  // a intro volta a disparar, porque não foi ouvida
  CHECK(spoke(s.step(206), "a"));
}

TEST_CASE("setor dispara ao entrar e trecho once não repete") {
  Sim s;
  s.cfg.idleEnabled = false;
  s.step(0);
  s.in.x = s.in.y = 150;
  CHECK(spoke(s.step(5), "s"));
  s.finishSpeech();
  s.step(6);
  CHECK(s.n.state() == State::Idle);
  CHECK(s.n.heard().count("15/sec") == 1);
  s.in.x = s.in.y = 0;
  s.step(7);
  s.in.x = s.in.y = 150;
  CHECK(!spoke(s.step(8), "s"));
}

TEST_CASE("mudar de mapa para a fala e zera a visita") {
  Sim s;
  s.step(0);
  CHECK(spoke(s.step(20), "a"));
  s.in.mapId = 50;
  CHECK(stopped(s.step(21)));
  CHECK(s.n.state() == State::Idle);
  s.in.mapId = 15;
  s.step(22);
  CHECK(s.step(41).empty());
  CHECK(spoke(s.step(42), "a"));
}

TEST_CASE("idle só dispara após silêncio longo e com nada na fila") {
  Sim s;
  s.step(0);
  s.step(20);
  s.finishSpeech();
  s.step(21);
  s.step(22);
  s.finishSpeech();
  s.step(23);  // intro terminou em t=23
  CHECK(s.step(200).empty());
  CHECK(spoke(s.step(203), "i"));
}

TEST_CASE("mapa aberto e loading também bloqueiam") {
  Sim s;
  s.step(0);
  s.in.mapOpen = true;
  CHECK(s.step(20).empty());
  s.in.mapOpen = false;
  s.in.gameplay = false;
  CHECK(s.step(30).empty());
  s.in.gameplay = true;
  CHECK(s.step(34).empty());
  CHECK(spoke(s.step(35), "a"));
}

TEST_CASE("desativar para a fala e reativar trata o mapa como chegada nova") {
  Sim s;
  s.step(0);
  s.step(20);
  s.cfg.enabled = false;
  CHECK(stopped(s.step(21)));
  s.cfg.enabled = true;
  CHECK(s.step(22).empty());
  CHECK(spoke(s.step(42), "a"));
}

TEST_CASE("pular marca como ouvido") {
  Sim s;
  s.step(0);
  s.step(20);
  CHECK(stopped(s.n.skip(21)));
  CHECK(s.n.state() == State::Idle);
  CHECK(!spoke(s.step(30), "a"));
}

TEST_CASE("fala identifica mapa, trecho e linha para achar o áudio gravado") {
  Sim s;
  s.step(0);
  auto a = s.step(20);
  REQUIRE(a.size() == 1);
  CHECK(a[0].mapId == 15);
  CHECK(a[0].segmentId == "intro");
  CHECK(a[0].lineIndex == 0);
  s.finishSpeech();
  s.step(21);
  a = s.step(22);
  REQUIRE(a.size() == 1);
  CHECK(a[0].lineIndex == 1);
}

TEST_CASE("ponto dentro de polígono") {
  narr::Polygon p{{0, 0}, {10, 0}, {10, 10}, {0, 10}};
  CHECK(pointInPolygon(p, 5, 5));
  CHECK_FALSE(pointInPolygon(p, 15, 5));
}

TEST_CASE("todos os roteiros e setores reais carregam") {
  namespace fs = std::filesystem;
  const fs::path dir = fs::path(NARR_DATA) / "scripts" / "pt-BR";
  int count = 0;
  for (auto& e : fs::directory_iterator(dir)) {
    std::ifstream f(e.path(), std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    MapScript m;
    std::string err;
    INFO(e.path().string() << ": " << err);
    REQUIRE(parseMapScript(ss.str(), m, err));
    CHECK(m.segments.size() >= 2);
    ++count;
  }
  CHECK(count == 32);
  std::ifstream f(fs::path(NARR_DATA) / "sectors.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::map<uint32_t, std::map<int, narr::Polygon>> sectors;
  std::string err;
  REQUIRE(parseSectors(ss.str(), sectors, err));
  CHECK(sectors.size() == 30);
  CHECK(sectors[15].count(65) == 1);
}
