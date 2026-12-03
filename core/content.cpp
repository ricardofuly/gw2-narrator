#include "core/content.hpp"

#include <nlohmann/json.hpp>

namespace narr {

using nlohmann::json;

bool parseMapScript(const std::string& text, MapScript& out, std::string& err) {
  try {
    const json j = json::parse(text);
    MapScript m;
    m.mapId = j.at("mapId").get<uint32_t>();
    m.name = j.value("name", "");
    m.version = j.value("version", 0);
    for (const auto& s : j.at("segments")) {
      Segment seg;
      seg.id = s.at("id").get<std::string>();
      const auto& t = s.at("trigger");
      const std::string type = t.at("type").get<std::string>();
      if (type == "map_enter") {
        seg.type = TriggerType::MapEnter;
        seg.delaySec = t.value("delaySec", 20.0);
      } else if (type == "sector") {
        seg.type = TriggerType::Sector;
        seg.sectorId = t.at("sectorId").get<int>();
      } else if (type == "idle") {
        seg.type = TriggerType::Idle;
        seg.minSec = t.value("minSec", 180.0);
      } else {
        continue;
      }
      seg.once = s.value("once", false);
      for (const auto& l : s.at("lines")) seg.lines.push_back({l.value("role", "narrador"), l.at("text").get<std::string>()});
      if (!seg.lines.empty()) m.segments.push_back(std::move(seg));
    }
    out = std::move(m);
    return true;
  } catch (const std::exception& e) {
    err = e.what();
    return false;
  }
}

bool parseSectors(const std::string& text, std::map<uint32_t, std::map<int, Polygon>>& out, std::string& err) {
  try {
    const json j = json::parse(text);
    std::map<uint32_t, std::map<int, Polygon>> res;
    for (const auto& [mapKey, sectors] : j.items()) {
      auto& dst = res[static_cast<uint32_t>(std::stoul(mapKey))];
      for (const auto& [secKey, pts] : sectors.items()) {
        Polygon poly;
        for (const auto& p : pts) poly.emplace_back(p.at(0).get<double>(), p.at(1).get<double>());
        dst[std::stoi(secKey)] = std::move(poly);
      }
    }
    out = std::move(res);
    return true;
  } catch (const std::exception& e) {
    err = e.what();
    return false;
  }
}

bool pointInPolygon(const Polygon& poly, double x, double y) {
  bool inside = false;
  const size_t n = poly.size();
  for (size_t i = 0, k = n - 1; i < n; k = i++) {
    const auto [xi, yi] = poly[i];
    const auto [xk, yk] = poly[k];
    if ((yi > y) != (yk > y) && x < (xk - xi) * (y - yi) / (yk - yi) + xi) inside = !inside;
  }
  return inside;
}

}  // namespace narr
