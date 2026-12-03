#pragma once
// Divide uma fala em blocos de legenda (no máximo ~2 linhas) e distribui o tempo entre eles.
#include <string>
#include <vector>

namespace narr {

struct SubtitleChunk {
  std::string text;
  double start = 0;  // fração da fala (0..1) em que o bloco aparece
  double end = 1;
};

// Quebra em frases e agrupa frases curtas até maxChars caracteres. Frases maiores que isso
// são quebradas em vírgulas ou, em último caso, entre palavras. O tempo de cada bloco é
// proporcional ao número de caracteres.
std::vector<SubtitleChunk> splitSubtitle(const std::string& text, size_t maxChars = 90);

// Índice do bloco que deve aparecer quando a fala está em `progress` (0..1).
size_t chunkAt(const std::vector<SubtitleChunk>& chunks, double progress);

// Quantidade de caracteres (code points) de um texto UTF-8.
size_t utf8Length(const std::string& s);

}  // namespace narr
