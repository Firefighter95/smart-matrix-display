#include "message_screen.h"

#include <ArduinoJson.h>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace {
String eventTime(uint32_t at) {
  const time_t current = time(nullptr);
  if (current < 1700000000) return "";
  const time_t when = current - static_cast<time_t>((millis() - at) / 1000);
  struct tm utc;
  gmtime_r(&when, &utc);
  char text[25];
  strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &utc);
  return String(text);
}
void eventMetadata(JsonObject target, const matrix::Event& e) {
  target["id"] = e.id.c_str(); target["layoutId"] = e.layout.c_str();
  target["source"] = e.source.c_str(); target["type"] = e.type.c_str();
  target["priority"] = e.priority; target["duration"] = e.durationMs / 1000;
  target["hold"] = e.hold;
  target["sensorRevision"] = e.sensorRevision;
  target["payload"].to<JsonObject>();
  target["interruptible"] = e.interruptible; target["resumeAllowed"] = e.resumeAllowed;
  target["createdAt"] = e.startedAt ? eventTime(e.startedAt) : String("");
  target["expiresAt"] = "";
}
}  // namespace

void MessageScreen::begin() { lastRenderAt_ = 0; }

bool MessageScreen::showMessage(const String& json, String* result) { return show(json, false, result); }
bool MessageScreen::showEvent(const String& json, String* result) { return show(json, true, result); }

bool MessageScreen::show(const String& json, bool event, String* result) {
  JsonDocument document;
  if (json.length() > 8192 || deserializeJson(document, json) != DeserializationError::Ok || !document.is<JsonObject>()) return false;
  if (!event && !document["message"].is<const char*>()) return false;
  if (event && (!document["source"].is<const char*>() || !document["type"].is<const char*>())) return false;
  const int priority = document["priority"] | (event ? 50 : 60);
  const int duration = document["duration"] | (event ? 15 : 20);
  if (duration < 1 || duration > 86400) return false;
  const int ttl = document["ttl"] | (duration + 300);
  if (priority < 0 || priority > 100 || ttl < 1 || ttl > 172800) return false;
  const String layoutId = document["layoutId"] | "generic-message";
  const String source = document["source"] | "api";
  const String type = document["type"] | "message";
  const String requestedId = document["id"] | "";
  if (layoutId.length() > 96 || source.length() > 64 || type.length() > 64 || requestedId.length() > 128) return false;
  // Temporary previews are a draft, not a configuration write.
  if (!document["previewLayout"].isNull()) {
    const auto preview = document["previewLayout"].as<JsonObjectConst>();
    if (source != "portal" || type != "layout_preview" || priority > 10 || duration > 10 ||
        (document["hold"] | false) || !(document["interruptible"] | true) || preview.isNull() ||
        !preview["elements"].is<JsonArrayConst>() || preview["elements"].size() > 64 ||
        (preview["width"] | 0) != 128 || (preview["height"] | 0) != 64) return false;
  }

  std::lock_guard<std::mutex> lock(mutex_);
  const uint32_t now = millis();
  const String id = requestedId.isEmpty() ? String("event-") + now + "-" + (++sequence_) : requestedId;
  matrix::Event e;
  e.id = id.c_str(); e.layout = layoutId.c_str(); e.source = source.c_str(); e.type = type.c_str();
  e.priority = static_cast<uint8_t>(priority);
  e.durationMs = e.remainingMs = static_cast<uint32_t>(duration) * 1000UL;
  e.ttlAt = now + static_cast<uint32_t>(ttl) * 1000UL;
  e.hold = document["hold"] | false;
  e.interruptible = document["interruptible"] | true;
  e.resumeAllowed = document["resumeAllowed"] | true;
  e.json = json.c_str();
  const auto admission = queue_.receive(std::move(e), now);
  if (result) {
    document["id"] = id;
    document["source"] = source;
    document["type"] = type;
    document["layoutId"] = layoutId;
    document["duration"] = duration;
    document["priority"] = priority;
    document["disposition"] = admission == matrix::Admission::displayed ? "DISPLAYED" :
                              admission == matrix::Admission::queued ? "QUEUED" :
                              admission == matrix::Admission::duplicate ? "DUPLICATE" : "FAILED";
    document.remove("previewLayout");
    *result = "";
    serializeJson(document, *result);
  }
  return admission != matrix::Admission::full;
}

bool MessageScreen::active() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return queue_.current() != nullptr;
}
void MessageScreen::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  queue_.clear(millis());
}
void MessageScreen::skip() {
  std::lock_guard<std::mutex> lock(mutex_);
  queue_.skip(millis());
}
bool MessageScreen::cancel(const String& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  return queue_.cancel(id.c_str(), millis());
}
bool MessageScreen::updateSensors(const String& id, JsonObjectConst values) {
  if (!id.startsWith("ha-layout:") || id.length() > 128 || values.isNull() || values.size() > 64) return false;
  for (JsonPairConst pair : values) {
    if (strlen(pair.key().c_str()) > 64 || !pair.value().is<const char*>() ||
        strlen(pair.value().as<const char*>()) > 320) return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  queue_.tick(millis());
  const auto* event = queue_.find(id.c_str());
  if (!event || event->source != "home_assistant" || event->type != "layout") return false;
  JsonDocument document;
  if (deserializeJson(document, event->json.c_str()) != DeserializationError::Ok) return false;
  document["payload"]["sensors"] = values;
  if (document.overflowed() || measureJson(document) > 8192) return false;
  String updated;
  serializeJson(document, updated);
  if (updated.length() != measureJson(document)) return false;
  return queue_.updateJson(id.c_str(), updated.c_str());
}
void MessageScreen::addStatus(JsonDocument& status) const {
  std::lock_guard<std::mutex> lock(mutex_);
  status["event_queue_version"] = 1;
  status["live_sensor_updates"] = true;
  status["queue_length"] = queue_.pending().size();
  JsonArray ids = status["active_event_ids"].to<JsonArray>();
  if (const auto* current = queue_.current()) {
    eventMetadata(status["active_event"].to<JsonObject>(), *current);
    ids.add(current->id.c_str());
  }
  JsonArray pending = status["event_queue"].to<JsonArray>();
  for (const auto& event : queue_.pending()) {
    ids.add(event.id.c_str());
    eventMetadata(pending.add<JsonObject>(), event);
  }
}
String MessageScreen::historyJson() const {
  std::lock_guard<std::mutex> lock(mutex_);
  JsonDocument doc;
  JsonArray list = doc.to<JsonArray>();
  for (auto it = queue_.history().rbegin(); it != queue_.history().rend(); ++it) {
    JsonObject item = list.add<JsonObject>();
    item["result"] = it->result.c_str();
    item["timestamp"] = eventTime(it->at);
    item["uptimeMs"] = it->at;
    JsonObject e = item["event"].to<JsonObject>();
    e["id"] = it->id.c_str(); e["source"] = it->source.c_str(); e["type"] = it->type.c_str();
    e["layoutId"] = it->layout.c_str(); e["priority"] = it->priority; e["duration"] = it->durationMs / 1000;
    e["payload"].to<JsonObject>(); // History intentionally excludes private message contents.
  }
  String result; serializeJson(doc, result); return result;
}
String MessageScreen::diagnosticsJson() const {
  std::lock_guard<std::mutex> lock(mutex_);
  JsonDocument doc;
  doc["queueLength"] = queue_.pending().size();
  doc["acceptedEvents"] = queue_.accepted(); doc["rejectedEvents"] = queue_.rejected();
  doc["freeHeap"] = ESP.getFreeHeap(); doc["minFreeHeap"] = ESP.getMinFreeHeap();
  String result; serializeJson(doc, result); return result;
}

void MessageScreen::update() {
  std::lock_guard<std::mutex> lock(mutex_);
  const uint32_t now = millis();
  queue_.tick(now);
  if (!queue_.current()) {
    if (display_.mode() == DisplayMode::MESSAGE) display_.setMode(idleMode_);
    lastRenderedId_ = "";
    return;
  }
  if (!display_.output() || display_.mode() == DisplayMode::OFF || display_.mode() == DisplayMode::SLEEP) return;
  if (display_.mode() != DisplayMode::MESSAGE) {
    idleMode_ = display_.mode() == DisplayMode::WEATHER ? DisplayMode::WEATHER : DisplayMode::CLOCK;
    display_.setMode(DisplayMode::MESSAGE);
    lastRenderedId_ = "";
  }
  const String id = queue_.current()->id.c_str();
  if (id == lastRenderedId_ && now - lastRenderAt_ < 100) return;
  lastRenderedId_ = id;
  lastRenderAt_ = now;
  render();
}

void MessageScreen::render() {
  JsonDocument config;
  if (deserializeJson(config, config_.json()) != DeserializationError::Ok) return;
  JsonDocument message;
  if (deserializeJson(message, queue_.current()->json.c_str()) != DeserializationError::Ok) return;
  JsonObject root = message.as<JsonObject>();
  const bool isEvent = root["payload"].is<JsonObject>();
  JsonObjectConst payload;
  if (isEvent) payload = root["payload"].as<JsonObjectConst>();
  else payload = root;
  const String layoutId = String(queue_.current()->layout.c_str());
  const JsonObject clock = config["clock"].as<JsonObject>();
  const String backgroundHex = clock["backgroundColor"] | "#000000";
  const long backgroundValue = backgroundHex.startsWith("#") ? strtol(backgroundHex.substring(1).c_str(), nullptr, 16) : 0;
  const uint16_t background = display_.output()->color565((backgroundValue >> 16) & 0xFF, (backgroundValue >> 8) & 0xFF, backgroundValue & 0xFF);
  if (root["previewLayout"].is<JsonObject>()) {
    renderer_.render(root["previewLayout"].as<JsonObject>(), payload, clock, background);
    return;
  }
  JsonArray layouts = config["layouts"].as<JsonArray>();
  for (JsonObject layout : layouts) {
    if (String(layout["id"] | "") == layoutId) {
      renderer_.render(layout, payload, clock, background);
      return;
    }
  }

  // Fallback for devices with a config created before the standard message
  // layout was added.
  display_.output()->fillScreen(background);
  display_.output()->setTextColor(display_.output()->color565(114, 230, 168));
  display_.output()->setTextSize(2);
  display_.output()->setCursor(4, 7);
  String fallbackTitle = payload["title"] | "BERICHT";
  if (fallbackTitle.isEmpty()) fallbackTitle = "BERICHT";
  const String fallbackMessage = payload["message"] | "";
  display_.output()->print(fallbackTitle.substring(0, 10));
  display_.output()->drawFastHLine(4, 25, 120, display_.output()->color565(67, 80, 111));
  display_.output()->setTextColor(0xFFFF);
  display_.output()->setTextSize(1);
  String body = fallbackMessage;
  body.replace("\r", "");
  // Retain long messages in compact, paged display lines rather than cutting
  // all text after the first twenty characters.
  std::vector<String> lines;
  while (!body.isEmpty() && lines.size() < 200) {
    const int length = static_cast<int>(body.length());
    int end = min(20, length);
    const int newline = body.indexOf('\n');
    if (newline >= 0 && newline <= end) end = newline;
    else if (length > end && body[end] != ' ') {
      const int space = body.lastIndexOf(' ', end - 1);
      if (space > 0) end = space;
    }
    lines.push_back(body.substring(0, end));
    if (end < length && (body[end] == ' ' || body[end] == '\n')) ++end;
    body = body.substring(end);
  }
  const size_t pageCount = max<size_t>(1, (lines.size() + 3) / 4);
  const size_t page = ((millis() - queue_.current()->startedAt) / 3000) % pageCount;
  for (size_t row = 0; row < 4 && page * 4 + row < lines.size(); ++row) {
    display_.output()->setCursor(4, 30 + row * 8);
    display_.output()->print(lines[page * 4 + row]);
  }
  display_.drawAudioIndicator();
  display_.output()->present();
}
