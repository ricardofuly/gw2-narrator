#include "core/narrator.hpp"

#include <algorithm>

namespace narr {

const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "Ocioso";
    case State::Playing: return "Tocando";
    case State::Gap: return "Entre falas";
    case State::Paused: return "Pausado";
  }
  return "?";
}

const Line* Narrator::currentLine() const {
  if (!current_ || lineIdx_ >= current_->lines.size()) return nullptr;
  return &current_->lines[lineIdx_];
}

std::string Narrator::key(const Segment& s) const { return std::to_string(mapId_) + "/" + s.id; }

bool Narrator::done(const Segment& s) const {
  return s.once ? heard_.count(key(s)) > 0 : visitPlayed_.count(s.id) > 0;
}

bool Narrator::queuedOrCurrent(const Segment& s) const {
  return current_ == &s || std::find(queue_.begin(), queue_.end(), &s) != queue_.end();
}

void Narrator::enqueue(const Segment& s, bool front) {
  if (done(s) || queuedOrCurrent(s)) return;
  if (front) queue_.push_front(&s);
  else queue_.push_back(&s);
}

void Narrator::onMapChange(const Inputs& in, std::vector<Action>& out) {
  if (state_ == State::Playing) out.push_back({Action::Stop});
  state_ = State::Idle;
  current_ = nullptr;
  queue_.clear();
  visitPlayed_.clear();
  insideSectors_.clear();
  mapId_ = in.mapId;
  visitStart_ = in.now;
  lastNarrationEnd_ = in.now;
}

void Narrator::evaluateTriggers(const Inputs& in, const Config& cfg) {
  auto it = content_->maps.find(mapId_);
  if (it == content_->maps.end()) return;
  const auto secIt = content_->sectors.find(mapId_);

  for (const auto& seg : it->second.segments) {
    switch (seg.type) {
      case TriggerType::MapEnter:
        if (in.now - visitStart_ >= seg.delaySec) enqueue(seg, true);
        break;
      case TriggerType::Sector: {
        if (secIt == content_->sectors.end()) break;
        auto poly = secIt->second.find(seg.sectorId);
        if (poly == secIt->second.end()) break;
        const bool inside = pointInPolygon(poly->second, in.x, in.y);
        const bool wasInside = insideSectors_.count(seg.sectorId) > 0;
        if (inside && !wasInside) {
          insideSectors_.insert(seg.sectorId);
          enqueue(seg, false);
        } else if (!inside && wasInside) {
          insideSectors_.erase(seg.sectorId);
        }
        break;
      }
      case TriggerType::Idle:
        if (cfg.idleEnabled && queue_.empty() && !current_ && in.now - lastNarrationEnd_ >= seg.minSec)
          enqueue(seg, false);
        break;
    }
  }
}

Action Narrator::speakCurrent() {
  speakingId_ = nextId_++;
  const Line& l = current_->lines[lineIdx_];
  return {Action::Speak, speakingId_, l.role, l.text, mapId_, current_->id, lineIdx_};
}

void Narrator::finishCurrent(double now) {
  if (current_) {
    if (current_->once) heard_.insert(key(*current_));
    visitPlayed_.insert(current_->id);
  }
  current_ = nullptr;
  lineIdx_ = 0;
  lastNarrationEnd_ = now;
  state_ = State::Idle;
}

std::vector<Action> Narrator::update(const Inputs& in, const Config& cfg) {
  std::vector<Action> out;
  if (!cfg.enabled) {
    if (state_ != State::Idle || current_) out = reset();
    mapId_ = 0;  // ao reativar, o mapa atual conta como chegada nova
    return out;
  }
  if (in.mapId != mapId_) onMapChange(in, out);
  if (in.mapId == 0) return out;

  const bool blocked = !in.gameplay || in.inCombat || in.mapOpen;
  if (blocked) lastBlocked_ = in.now;
  const bool clear = !blocked && in.now - lastBlocked_ >= cfg.resumeDelaySec;

  evaluateTriggers(in, cfg);

  switch (state_) {
    case State::Playing:
      if (blocked) {
        out.push_back({Action::Stop});
        state_ = State::Paused;
        pausedAt_ = in.now;
      } else if (in.lastCompleted >= speakingId_) {
        if (++lineIdx_ < current_->lines.size()) {
          state_ = State::Gap;
          gapUntil_ = in.now + cfg.gapBetweenLinesSec;
        } else {
          finishCurrent(in.now);
        }
      }
      break;
    case State::Gap:
      if (blocked) {
        state_ = State::Paused;
        pausedAt_ = in.now;
      } else if (in.now >= gapUntil_) {
        out.push_back(speakCurrent());
        state_ = State::Playing;
      }
      break;
    case State::Paused:
      if (in.now - pausedAt_ > cfg.dropAfterPauseSec) {
        current_ = nullptr;  // não conta como ouvido: volta a disparar depois
        lineIdx_ = 0;
        state_ = State::Idle;
      } else if (clear) {
        out.push_back(speakCurrent());  // retoma do início da frase interrompida
        state_ = State::Playing;
      }
      break;
    case State::Idle:
      break;
  }

  if (state_ == State::Idle && clear && !queue_.empty()) {
    current_ = queue_.front();
    queue_.pop_front();
    lineIdx_ = 0;
    out.push_back(speakCurrent());
    state_ = State::Playing;
  }
  return out;
}

std::vector<Action> Narrator::skip(double now) {
  std::vector<Action> out;
  if (!current_) return out;
  if (state_ == State::Playing) out.push_back({Action::Stop});
  finishCurrent(now);
  return out;
}

std::vector<Action> Narrator::reset() {
  std::vector<Action> out;
  if (state_ == State::Playing) out.push_back({Action::Stop});
  state_ = State::Idle;
  current_ = nullptr;
  lineIdx_ = 0;
  queue_.clear();
  return out;
}

}  // namespace narr
