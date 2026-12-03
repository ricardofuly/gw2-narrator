#include "core/subtitles.hpp"

#include <algorithm>

namespace narr {

size_t utf8Length(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s)
    if ((c & 0xC0) != 0x80) ++n;
  return n;
}

namespace {

std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(' ');
  if (b == std::string::npos) return {};
  const auto e = s.find_last_not_of(' ');
  return s.substr(b, e - b + 1);
}

// Divide depois de cada caractere em `marks` seguido de espaço.
std::vector<std::string> splitAfter(const std::string& text, const std::string& marks) {
  std::vector<std::string> out;
  size_t start = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if (marks.find(text[i]) != std::string::npos && (i + 1 == text.size() || text[i + 1] == ' ')) {
      out.push_back(trim(text.substr(start, i + 1 - start)));
      start = i + 1;
    }
  }
  if (start < text.size()) {
    auto rest = trim(text.substr(start));
    if (!rest.empty()) out.push_back(rest);
  }
  return out;
}

// Quebra um pedaço longo demais em partes de até maxChars, entre palavras.
std::vector<std::string> splitWords(const std::string& text, size_t maxChars) {
  std::vector<std::string> out;
  std::string cur;
  size_t start = 0;
  while (start < text.size()) {
    size_t sp = text.find(' ', start);
    std::string word = text.substr(start, sp == std::string::npos ? std::string::npos : sp - start);
    start = sp == std::string::npos ? text.size() : sp + 1;
    if (!cur.empty() && utf8Length(cur) + 1 + utf8Length(word) > maxChars) {
      out.push_back(cur);
      cur.clear();
    }
    cur += (cur.empty() ? "" : " ") + word;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

}  // namespace

std::vector<SubtitleChunk> splitSubtitle(const std::string& text, size_t maxChars) {
  // 1. frases; 2. frases longas em vírgulas; 3. pedaços ainda longos entre palavras
  std::vector<std::string> pieces;
  for (const auto& sentence : splitAfter(text, ".!?:")) {
    if (utf8Length(sentence) <= maxChars) {
      pieces.push_back(sentence);
      continue;
    }
    for (const auto& clause : splitAfter(sentence, ",;")) {
      if (utf8Length(clause) <= maxChars) pieces.push_back(clause);
      else
        for (const auto& w : splitWords(clause, maxChars)) pieces.push_back(w);
    }
  }
  // agrupa pedaços curtos vizinhos
  std::vector<std::string> groups;
  for (const auto& p : pieces) {
    if (!groups.empty() && utf8Length(groups.back()) + 1 + utf8Length(p) <= maxChars) groups.back() += " " + p;
    else groups.push_back(p);
  }
  // tempo proporcional ao tamanho
  size_t total = 0;
  for (const auto& g : groups) total += utf8Length(g);
  std::vector<SubtitleChunk> out;
  double t = 0;
  for (const auto& g : groups) {
    const double len = total ? static_cast<double>(utf8Length(g)) / static_cast<double>(total) : 1.0;
    out.push_back({g, t, t + len});
    t += len;
  }
  if (!out.empty()) out.back().end = 1.0;
  return out;
}

size_t chunkAt(const std::vector<SubtitleChunk>& chunks, double progress) {
  if (chunks.empty()) return 0;
  progress = std::clamp(progress, 0.0, 1.0);
  for (size_t i = 0; i < chunks.size(); ++i)
    if (progress < chunks[i].end) return i;
  return chunks.size() - 1;
}

}  // namespace narr
