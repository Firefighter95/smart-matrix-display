#pragma once

// Pure C++ event scheduling; no Arduino dependencies, so edge cases can be tested on CI.
#include <cstdint>
#include <string>
#include <vector>
#include <utility>
#include <algorithm>

namespace matrix {
struct Event {
  std::string id, layout, source, type, json;
  uint8_t priority = 50;
  uint32_t durationMs = 20000, remainingMs = 20000, ttlAt = 0, startedAt = 0;
  uint32_t sensorRevision = 0;
  bool hold = false, interruptible = true, resumeAllowed = true, resumed = false;
};
struct EventRecord {
  std::string id, layout, source, type, result;
  uint8_t priority;
  uint32_t durationMs, at;
};
enum class Admission { displayed, queued, duplicate, full };
class EventQueue {
public:
  static constexpr size_t MAX_PENDING = 8, MAX_HISTORY = 40;
  const Event* current() const { return hasCurrent_ ? &current_ : nullptr; }
  const std::vector<Event>& pending() const { return pending_; }
  const std::vector<EventRecord>& history() const { return history_; }
  uint32_t accepted() const { return accepted_; }
  uint32_t rejected() const { return rejected_; }
  const Event* find(const std::string& id) const {
    if (hasCurrent_ && current_.id == id) return &current_;
    for (const auto& event : pending_) if (event.id == id) return &event;
    return nullptr;
  }
  bool updateJson(const std::string& id, std::string json) {
    if (hasCurrent_ && current_.id == id) { current_.json = std::move(json); ++current_.sensorRevision; return true; }
    for (auto& event : pending_) if (event.id == id) { event.json = std::move(json); ++event.sensorRevision; return true; }
    return false;
  }
  bool contains(const std::string& id) const {
    if (hasCurrent_ && current_.id == id) return true;
    for (const auto& event : pending_) if (event.id == id) return true;
    return false;
  }
  Admission receive(Event event, uint32_t now) {
    tick(now);
    if (contains(event.id)) return Admission::duplicate;
    if (!hasCurrent_) {
      activate(std::move(event), now); ++accepted_; return Admission::displayed;
    }
    if (event.priority > current_.priority && current_.interruptible) {
      record(current_, "INTERRUPTED", now);
      if (current_.resumeAllowed && !expired(current_, now)) {
        if (!current_.hold) {
          const uint32_t elapsed = now - current_.startedAt;
          current_.remainingMs = elapsed >= current_.remainingMs ? 0 : current_.remainingMs - elapsed;
        }
        current_.resumed = true;
        if (current_.hold || current_.remainingMs) enqueue(std::move(current_), now);
      }
      activate(std::move(event), now); ++accepted_; return Admission::displayed;
    }
    if (!enqueue(std::move(event), now)) { ++rejected_; return Admission::full; }
    ++accepted_; return Admission::queued;
  }
  void tick(uint32_t now) {
    for (auto it = pending_.begin(); it != pending_.end();) {
      if (expired(*it, now)) { record(*it, "EXPIRED", now); it = pending_.erase(it); }
      else ++it;
    }
    if (hasCurrent_ &&
        (expired(current_, now) || (!current_.hold && now - current_.startedAt >= current_.remainingMs))) {
      record(current_, "EXPIRED", now); hasCurrent_ = false;
      current_ = Event{};
    }
    if (!hasCurrent_) next(now);
  }
  bool cancel(const std::string& id, uint32_t now) {
    bool found = false;
    if (hasCurrent_ && current_.id == id) {
      record(current_, "IGNORED", now); hasCurrent_ = false; current_ = Event{}; found = true;
    }
    for (auto it = pending_.begin(); it != pending_.end();) {
      if (it->id == id) { record(*it, "IGNORED", now); it = pending_.erase(it); found = true; }
      else ++it;
    }
    tick(now);
    return found;
  }
  void skip(uint32_t now) {
    if (hasCurrent_) { record(current_, "IGNORED", now); hasCurrent_ = false; current_ = Event{}; }
    tick(now);
  }
  void clear(uint32_t now) {
    if (hasCurrent_) record(current_, "IGNORED", now);
    for (const auto& event : pending_) record(event, "IGNORED", now);
    pending_.clear(); current_ = Event{}; hasCurrent_ = false;
  }
private:
  Event current_;
  bool hasCurrent_ = false;
  uint32_t accepted_ = 0, rejected_ = 0;
  std::vector<Event> pending_;
  std::vector<EventRecord> history_;

  static bool expired(const Event& event, uint32_t now) {
    return !event.hold && static_cast<int32_t>(now - event.ttlAt) >= 0;
  }
  void record(const Event& event, const char* result, uint32_t now) {
    if (history_.size() == MAX_HISTORY) history_.erase(history_.begin());
    history_.push_back({event.id, event.layout, event.source, event.type, result, event.priority, event.durationMs, now});
  }
  bool enqueue(Event event, uint32_t now) {
    if (pending_.size() == MAX_PENDING) {
      // Preserve older FIFO items at equal priority, replace newest lowest only for a higher priority.
      auto lowest = pending_.end() - 1;
      for (auto it = pending_.begin(); it != pending_.end(); ++it)
        if (it->priority <= lowest->priority) lowest = it;
      if (event.priority <= lowest->priority) { record(event, "FAILED", now); return false; }
      record(*lowest, "FAILED", now); pending_.erase(lowest);
    }
    record(event, "QUEUED", now);
    auto pos = pending_.begin();
    while (pos != pending_.end() && pos->priority >= event.priority) ++pos;
    pending_.insert(pos, std::move(event)); return true;
  }
  void activate(Event event, uint32_t now) {
    event.startedAt = now;
    record(event, event.resumed ? "RESUMED" : "DISPLAYED", now);
    current_ = std::move(event); hasCurrent_ = true;
  }
  void next(uint32_t now) {
    if (pending_.empty()) return;
    Event e = std::move(pending_.front()); pending_.erase(pending_.begin());
    activate(std::move(e), now);
  }
};
}  // namespace matrix
