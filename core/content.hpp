#pragma once
// Roteiros de narração e polígonos de setores. C++ puro, sem Windows/Nexus.
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace narr {

struct Line {
  std::string role;
  std::string text;
};

enum class TriggerType { MapEnter, Sector, Idle };

struct Segment {
  std::string id;
  TriggerType type = TriggerType::MapEnter;
  double delaySec = 0;  // MapEnter: tempo no mapa antes de tocar
  double minSec = 0;    // Idle: tempo sem narração antes de tocar
  int sectorId = 0;     // Sector
  bool once = false;    // toca uma vez só, para sempre (senão: uma vez por visita ao mapa)
  std::vector<Line> lines;
};

struct MapScript {
  uint32_t mapId = 0;
  std::string name;
  int version = 0;
  std::vector<Segment> segments;
};

using Polygon = std::vector<std::pair<double, double>>;

struct Content {
  std::map<uint32_t, MapScript> maps;
  std::map<uint32_t, std::map<int, Polygon>> sectors;  // mapId -> sectorId -> polígono (coords de continente)
};

// Interpreta um arquivo de roteiro. Segmentos com gatilho desconhecido são ignorados.
bool parseMapScript(const std::string& json, MapScript& out, std::string& err);
// Interpreta data/sectors.json: { "<mapId>": { "<sectorId>": [[x,y], ...] } }
bool parseSectors(const std::string& json, std::map<uint32_t, std::map<int, Polygon>>& out, std::string& err);

bool pointInPolygon(const Polygon& poly, double x, double y);

}  // namespace narr
