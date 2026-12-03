#include <doctest/doctest.h>

#include "core/subtitles.hpp"

using namespace narr;

TEST_CASE("fala curta vira um bloco só") {
  auto c = splitSubtitle("Bem-vindo a Queensdale.");
  REQUIRE(c.size() == 1);
  CHECK(c[0].text == "Bem-vindo a Queensdale.");
  CHECK(c[0].start == 0.0);
  CHECK(c[0].end == 1.0);
}

TEST_CASE("frases curtas se agrupam até o limite") {
  auto c = splitSubtitle("Trigo até o horizonte. Moinhos rangendo. Cheiro de terra.", 41);
  REQUIRE(c.size() == 2);
  CHECK(c[0].text == "Trigo até o horizonte. Moinhos rangendo.");
  CHECK(c[1].text == "Cheiro de terra.");
}

TEST_CASE("frase longa quebra em vírgula e depois entre palavras, sem perder texto") {
  const std::string t =
      "Os humanos perderam Ascalon para os charr, viram Orr afundar e assistiram aos próprios deuses partirem "
      "em silêncio, sem nenhuma palavra de despedida para quem ficou.";
  auto c = splitSubtitle(t, 60);
  CHECK(c.size() >= 3);
  std::string joined;
  for (auto& x : c) {
    CHECK(utf8Length(x.text) <= 60);
    joined += (joined.empty() ? "" : " ") + x.text;
  }
  CHECK(joined == t);
}

TEST_CASE("tempo cobre a fala inteira, em ordem, proporcional ao tamanho") {
  auto c = splitSubtitle("Aaaa aaaa aaaa aaaa. Bb.", 21);
  REQUIRE(c.size() == 2);
  CHECK(c[0].start == 0.0);
  CHECK(c[0].end == doctest::Approx(c[1].start));
  CHECK(c[1].end == 1.0);
  CHECK(c[0].end > 0.75);  // o primeiro bloco é bem maior
}

TEST_CASE("bloco certo para cada momento da fala") {
  auto c = splitSubtitle("Primeira frase aqui. Segunda frase aqui.", 25);
  REQUIRE(c.size() == 2);
  CHECK(chunkAt(c, 0.0) == 0);
  CHECK(chunkAt(c, 0.3) == 0);
  CHECK(chunkAt(c, 0.7) == 1);
  CHECK(chunkAt(c, 1.0) == 1);
  CHECK(chunkAt(c, 5.0) == 1);
  CHECK(chunkAt({}, 0.5) == 0);
}

TEST_CASE("acentos contam como um caractere") {
  CHECK(utf8Length("ação") == 4);
  CHECK(utf8Length("Tíria") == 5);
}
