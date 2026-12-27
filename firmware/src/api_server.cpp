#include "api_server.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#if __has_include("ota_local.h")
#include "ota_local.h"
#else
#define MATRIX_OTA_DIGEST ""
#endif
#include <esp_partition.h>
#include <nvs.h>
#include "json_memory.h"
#include <cstdlib>
#include <cstring>

namespace {
constexpr size_t MAX_JSON_BODY = 8192;

void collectJsonBody(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
  if (total == 0 || total > MAX_JSON_BODY || index + len > total) {
    request->abort();
    return;
  }
  if (index == 0) {
    request->_tempObject = calloc(total + 1, sizeof(char));
  }
  if (request->_tempObject == nullptr) {
    request->abort();
    return;
  }
  memcpy(static_cast<char*>(request->_tempObject) + index, data, len);
  static_cast<char*>(request->_tempObject)[index + len] = '\0';
}

bool parseJsonBody(AsyncWebServerRequest* request, JsonDocument& document) {
  if (request->_tempObject == nullptr) return false;
  const DeserializationError error = deserializeJson(document, static_cast<const char*>(request->_tempObject));
  free(request->_tempObject);
  request->_tempObject = nullptr;
  return !error && document.is<JsonObject>();
}
} // namespace

ApiServer::ApiServer(ConfigManager& config, AudioManager& audio, DisplayManager& display, LogManager& logs, WifiManager& wifi, TimeManager& time, WeatherScreen& weather, MessageScreen& message)
  : config_(config), audio_(audio), display_(display), logs_(logs), wifi_(wifi), time_(time), weather_(weather), message_(message) {}

void ApiServer::begin() {

  server_.on(AsyncURIMatcher::exact("/api/v1/status"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    String body = status_.json(wifi_.networkReady(), wifi_.rssi(), time_.synced(), display_.mode() != DisplayMode::OFF, display_.modeName(), wifi_.ip(), wifi_.hostname(), display_.brightness(), weather_.snapshotJson());
    MatrixJsonDocument response;
    MatrixJsonDocument configDocument;
    deserializeJson(response, body);
    deserializeJson(configDocument, config_.json());
    response["active_layout"] = configDocument["activeLayoutId"] | configDocument["clock"]["layout"] | "builder";
    response["profile"] = configDocument["activeProfileId"] | "normal";
    message_.addStatus(response);
    body = "";
    serializeJson(response, body);
    request->send(200, "application/json", body);
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/audio"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    request->send(200, "application/json", audio_.json());
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/audio/assist/start"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    if (!audio_.startAssist()) {
      ++apiErrors_; request->send(503, "application/json", "{\"ok\":false,\"error\":{\"code\":\"AUDIO_NOT_READY\",\"message\":\"Microfooncapture is niet beschikbaar.\"}}");
      return;
    }
    request->send(202, "application/json", "{\"ok\":true,\"state\":\"LISTENING\",\"mode\":\"hardware_test\"}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/audio/assist/stop"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    audio_.stopAssist();
    request->send(200, "application/json", "{\"ok\":true,\"state\":\"IDLE\"}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/audio/test"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    if (!audio_.speakerTest()) {
      ++apiErrors_; request->send(503, "application/json", "{\"ok\":false,\"error\":{\"code\":\"AUDIO_NOT_READY\",\"message\":\"Speaker-test is niet beschikbaar.\"}}");
      return;
    }
    request->send(202, "application/json", "{\"ok\":true,\"test\":\"440Hz\"}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/audio/playback/stop"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    audio_.stopPlayback();
    request->send(200, "application/json", "{\"ok\":true,\"state\":\"IDLE\"}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/audio/play-url"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["url"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_AUDIO_URL\",\"message\":\"url is verplicht.\"}}");
      return;
    }
    const String url = document["url"].as<String>();
    const String contentType = document["contentType"] | "audio/mpeg";
    if (!audio_.playUrl(url, contentType)) {
      ++apiErrors_; request->send(503, "application/json", "{\"ok\":false,\"error\":{\"code\":\"AUDIO_PLAYBACK_FAILED\",\"message\":\"Audio kon niet worden afgespeeld.\"}}");
      return;
    }
    request->send(202, "application/json", "{\"ok\":true,\"state\":\"RESPONDING\"}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/audio/volume"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["volume"].is<int>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_VOLUME\",\"message\":\"volume moet een getal van 0 tot 100 zijn.\"}}");
      return;
    }
    const int requested = document["volume"].as<int>();
    if (requested < 0 || requested > 100 || !audio_.setVolume(static_cast<uint8_t>(requested))) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_VOLUME\",\"message\":\"volume moet tussen 0 en 100 liggen.\"}}");
      return;
    }
    logs_.add(LogCategory::HOME_ASSISTANT, LogLevel::INFO, String("Speakervolume ingesteld op ") + requested + "%");
    request->send(200, "application/json", audio_.json());
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/wifi"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument response;
    response["connected"] = wifi_.connected();
    response["ap_mode"] = wifi_.apMode();
    response["ap_ssid"] = wifi_.apSsid();
    response["ssid"] = config_.wifiSsid();
    response["ip"] = wifi_.ip();
    response["hostname"] = wifi_.hostname();
    String body;
    serializeJson(response, body);
    request->send(200, "application/json", body);
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/wifi"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["ssid"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_WIFI\",\"message\":\"ssid is verplicht.\"}}");
      return;
    }
    const String ssid = document["ssid"].as<String>();
    const String password = document["password"] | "";
    const String hostname = document["hostname"] | "smartmatrix";
    if (!config_.saveWifi(ssid, password, hostname)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_WIFI\",\"message\":\"WiFi-velden zijn te lang.\"}}");
      return;
    }
    wifi_.configure(ssid, password, hostname);
    logs_.add(LogCategory::WIFI, LogLevel::INFO, "WiFi-configuratie opgeslagen");
    request->send(202, "application/json", "{\"ok\":true,\"reconnecting\":true}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/config"), HTTP_GET, [this](AsyncWebServerRequest* request) { ++apiRequests_; request->send(200, "application/json", config_.json()); });
  server_.on(AsyncURIMatcher::exact("/api/v1/config"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_CONFIG\",\"message\":\"Config moet een geldig JSON-object zijn.\"}}");
      return;
    }
    String body;
    serializeJson(document, body);
    if (!config_.saveJson(body)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_CONFIG\",\"message\":\"Config moet een geldig JSON-object zijn.\"}}");
      return;
    }
    MatrixJsonDocument saved;
    deserializeJson(saved, config_.json());
    const uint8_t requested = saved["display"]["brightness"] | 25;
    const uint8_t maximum = saved["display"]["maxBrightness"] | 100;
    display_.setBrightness(min(requested, maximum));
    if (!message_.active()) display_.setMode((saved["display"]["enabled"] | true) ? DisplayMode::CLOCK : DisplayMode::OFF);
    logs_.add(LogCategory::CONFIG, LogLevel::INFO, "Configuratie opgeslagen");
    request->send(200, "application/json", config_.json());
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/layouts"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (deserializeJson(document, config_.json()) != DeserializationError::Ok || !document["layouts"].is<JsonArray>()) {
      request->send(200, "application/json", "[]");
      return;
    }
    String body;
    serializeJson(document["layouts"], body);
    request->send(200, "application/json", body);
  });
  server_.on(AsyncURIMatcher::prefix("/api/v1/layouts/"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument layout;
    if (!parseJsonBody(request, layout) || !layout["id"].is<const char*>() || !layout["elements"].is<JsonArray>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_LAYOUT\",\"message\":\"Layout moet id en elements bevatten.\"}}");
      return;
    }
    const String pathPrefix = "/api/v1/layouts/";
    const String pathId = request->url().substring(pathPrefix.length());
    const String layoutId = layout["id"].as<String>();
    const int layoutWidth = layout["width"] | 0;
    const int layoutHeight = layout["height"] | 0;
    if (pathId.isEmpty() || pathId != layoutId || layoutWidth != 128 || layoutHeight != 64) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_LAYOUT\",\"message\":\"Layout-id of afmetingen zijn ongeldig.\"}}");
      return;
    }
    String layoutJson;
    serializeJson(layout, layoutJson);
    if (!config_.saveLayout(layoutJson)) {
      logs_.add(LogCategory::CONFIG, LogLevel::ERROR, config_.lastStorageError());
      MatrixJsonDocument failure;
      failure["ok"] = false;
      failure["error"]["code"] = "CONFIG_ERROR";
      failure["error"]["message"] = config_.lastStorageError();
      String body;
      serializeJson(failure, body);
      ++apiErrors_; request->send(500, "application/json", body);
      return;
    }
    logs_.add(LogCategory::BUILDER, LogLevel::INFO, String("Layout opgeslagen: ") + layoutId);
    String response;
    serializeJson(layout, response);
    request->send(200, "application/json", response);
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::prefix("/api/v1/layouts/"), HTTP_DELETE, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    const String pathPrefix = "/api/v1/layouts/";
    const String layoutId = request->url().substring(pathPrefix.length());
    MatrixJsonDocument document;
    if (layoutId.isEmpty() || deserializeJson(document, config_.json()) != DeserializationError::Ok) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_LAYOUT\",\"message\":\"Layout-id is ongeldig.\"}}");
      return;
    }
    JsonArray layouts = document["layouts"].as<JsonArray>();
    for (size_t index = 0; index < layouts.size(); ++index) {
      if (String(layouts[index]["id"] | "") == layoutId) layouts.remove(index--);
    }
    String fullConfig;
    serializeJson(document, fullConfig);
    if (!config_.saveJson(fullConfig)) {
      ++apiErrors_; request->send(500, "application/json", "{\"ok\":false,\"error\":{\"code\":\"CONFIG_ERROR\",\"message\":\"Layout kon niet worden verwijderd.\"}}");
      return;
    }
    request->send(200, "application/json", "{\"ok\":true}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/layout"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["layout_id"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_LAYOUT\",\"message\":\"layout_id is verplicht.\"}}");
      return;
    }
    MatrixJsonDocument patch;
    patch["activeLayoutId"] = document["layout_id"].as<String>();
    String patchBody;
    serializeJson(patch, patchBody);
    if (!config_.saveJson(patchBody)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_LAYOUT\",\"message\":\"Layout kon niet worden opgeslagen.\"}}");
      return;
    }
    if (!message_.active() && display_.mode() != DisplayMode::OFF) display_.setMode(DisplayMode::CLOCK);
    logs_.add(LogCategory::CONFIG, LogLevel::INFO, "Actieve layout gewijzigd");
    request->send(200, "application/json", "{\"ok\":true}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/profile"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["profile_id"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_PROFILE\",\"message\":\"profile_id is verplicht.\"}}");
      return;
    }
    MatrixJsonDocument patch;
    patch["activeProfileId"] = document["profile_id"].as<String>();
    String patchBody;
    serializeJson(patch, patchBody);
    if (!config_.saveJson(patchBody)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_PROFILE\",\"message\":\"Profiel kon niet worden opgeslagen.\"}}");
      return;
    }
    logs_.add(LogCategory::CONFIG, LogLevel::INFO, "Actief profiel gewijzigd");
    request->send(200, "application/json", "{\"ok\":true}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/layouts/show"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["layout_id"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_LAYOUT\",\"message\":\"layout_id is verplicht.\"}}");
      return;
    }
    const String layoutId = document["layout_id"].as<String>();
    MatrixJsonDocument config;
    deserializeJson(config, config_.json());
    bool exists = false;
    for (JsonObjectConst layout : config["layouts"].as<JsonArrayConst>()) {
      if (String(layout["id"] | "") == layoutId) { exists = true; break; }
    }
    if (!exists) {
      ++apiErrors_; request->send(404, "application/json", "{\"ok\":false,\"error\":{\"code\":\"LAYOUT_NOT_FOUND\",\"message\":\"Sla de layout eerst op het display op.\"}}");
      return;
    }
    document["layoutId"] = layoutId;
    document["source"] = "home_assistant";
    document["type"] = "layout";
    if (!document["payload"].is<JsonObject>()) document["payload"].to<JsonObject>();
    String body, result;
    serializeJson(document, body);
    if (!message_.showEvent(body, &result)) {
      ++apiErrors_; request->send(409, "application/json", "{\"ok\":false,\"error\":{\"code\":\"EVENT_REJECTED\",\"message\":\"Event ongeldig of wachtrij vol.\"}}");
      return;
    }
    logs_.add(LogCategory::EVENT, LogLevel::INFO, "Layout-event ontvangen");
    request->send(202, "application/json", result);
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/message"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["message"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_MESSAGE\",\"message\":\"message is verplicht.\"}}");
      return;
    }
    String body;
    serializeJson(document, body);
    String result;
    if (!message_.showMessage(body, &result)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_MESSAGE\",\"message\":\"Bericht kon niet worden gestart.\"}}");
      return;
    }
    logs_.add(LogCategory::API, LogLevel::INFO, "Message event ontvangen");
    request->send(202, "application/json", result);
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/events"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["source"].is<const char*>() || !document["type"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_EVENT\",\"message\":\"source en type zijn verplicht.\"}}");
      return;
    }
    String body;
    serializeJson(document, body);
    String result;
    if (!message_.showEvent(body, &result)) {
      ++apiErrors_; request->send(409, "application/json", "{\"ok\":false,\"error\":{\"code\":\"EVENT_REJECTED\",\"message\":\"Event ongeldig of wachtrij vol.\"}}");
      return;
    }
    logs_.add(LogCategory::EVENT, LogLevel::INFO, "Structured event ontvangen");
    request->send(202, "application/json", result);
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/weather"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["temperatureC"].is<float>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_WEATHER\",\"message\":\"temperatureC is verplicht.\"}}");
      return;
    }
    String weatherBody;
    serializeJson(document, weatherBody);
    if (!weather_.setSnapshot(weatherBody)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_WEATHER\",\"message\":\"Weather snapshot is ongeldig.\"}}");
      return;
    }
    // A builder clock consumes the same snapshot as live weather data. Do not
    // replace the selected builder layout with the legacy full-screen weather
    // mode; keep that mode available for installations that explicitly use it.
    // ConfigManager stores normalized compact JSON. Keep the mode decision
    // independent from the temporary ArduinoJson document so a large portal
    // configuration cannot make this route fall back to WEATHER accidentally.
    const String configJson = config_.json();
    const bool builderLayout = configJson.indexOf("\"layout\":\"builder\"") >= 0;
    if (!builderLayout && !message_.active() && display_.mode() != DisplayMode::OFF && display_.mode() != DisplayMode::SLEEP) display_.setMode(DisplayMode::WEATHER);
    logs_.add(LogCategory::WEATHER, LogLevel::INFO,
              builderLayout ? "Weather snapshot voor builder opgeslagen" : "Weather snapshot ontvangen");
    request->send(200, "application/json", weatherBody);
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/weather"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    request->send(200, "application/json", weather_.hasSnapshot() ? weather_.snapshotJson() : "{\"available\":false}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/brightness"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_JSON\",\"message\":\"Body moet geldig JSON zijn.\"}}");
      return;
    }
    const int brightness = document["brightness"] | -1;
    if (brightness < 0 || brightness > 100) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_BRIGHTNESS\",\"message\":\"brightness moet 0..100 zijn.\"}}");
      return;
    }
    MatrixJsonDocument patch;
    patch["display"]["brightness"] = brightness;
    String configBody;
    serializeJson(patch, configBody);
    if (!config_.saveJson(configBody)) {
      ++apiErrors_; request->send(500, "application/json", "{\"ok\":false,\"error\":{\"code\":\"CONFIG_ERROR\",\"message\":\"Helderheid kon niet worden opgeslagen.\"}}"); return;
    }
    display_.setBrightness(static_cast<uint8_t>(brightness));
    logs_.add(LogCategory::DISPLAY_LOG, LogLevel::INFO, "Brightness gewijzigd");
    request->send(200, "application/json", "{\"ok\":true}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/power"), HTTP_PUT, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document)) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_JSON\",\"message\":\"Body moet geldig JSON zijn.\"}}");
      return;
    }
    if (!document["enabled"].is<bool>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_POWER\",\"message\":\"enabled moet true of false zijn.\"}}"); return;
    }
    const bool enabled = document["enabled"].as<bool>();
    MatrixJsonDocument patch;
    patch["display"]["enabled"] = enabled;
    String configBody;
    serializeJson(patch, configBody);
    if (!config_.saveJson(configBody)) {
      ++apiErrors_; request->send(500, "application/json", "{\"ok\":false,\"error\":{\"code\":\"CONFIG_ERROR\",\"message\":\"Aan-uitstatus kon niet worden opgeslagen.\"}}"); return;
    }
    display_.setMode(enabled ? DisplayMode::CLOCK : DisplayMode::OFF);
    request->send(200, "application/json", enabled ? "{\"ok\":true,\"enabled\":true}" : "{\"ok\":true,\"enabled\":false}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/events/skip"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    message_.skip();
    logs_.add(LogCategory::QUEUE, LogLevel::INFO, "Event overgeslagen");
    request->send(200, "application/json", "{\"ok\":true}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/events/cancel"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["id"].is<const char*>()) {
      ++apiErrors_; request->send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"INVALID_EVENT_ID\",\"message\":\"id is verplicht.\"}}"); return;
    }
    message_.cancel(document["id"].as<String>());
    request->send(200, "application/json", "{\"ok\":true}");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/events/history"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    request->send(200, "application/json", message_.historyJson());
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/events/sensors"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument document;
    if (!parseJsonBody(request, document) || !document["id"].is<const char*>() || !document["values"].is<JsonObjectConst>()) {
      ++apiErrors_;
      request->send(400, "application/json", R"({"ok":false,"error":{"code":"INVALID_SENSORS","message":"id en values zijn verplicht."}})");
      return;
    }
    const bool updated = message_.updateSensors(document["id"].as<String>(), document["values"].as<JsonObjectConst>());
    request->send(200, "application/json", updated ? R"({"ok":true,"updated":true})" : R"({"ok":true,"updated":false})");
  }, nullptr, collectJsonBody);
  server_.on(AsyncURIMatcher::exact("/api/v1/capabilities"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    request->send(200, "application/json", "{\"eventQueue\":1,\"cancelEvent\":true,\"heldEvents\":true,\"temporaryPreview\":true,\"liveSensorUpdates\":true}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/diagnostics"), HTTP_GET, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    MatrixJsonDocument doc;
    deserializeJson(doc, message_.diagnosticsJson());
    doc["otaConfigured"] = strlen(MATRIX_OTA_DIGEST) == 64;
    doc["otaSlot"] = esp_ota_get_running_partition()->label;
    doc["otaAvailable"] = esp_ota_get_next_update_partition(nullptr) != nullptr;
    doc["portalBytes"] = LittleFS.totalBytes();
    doc["chip"] = ESP.getChipModel();
    doc["cpuMHz"] = ESP.getCpuFreqMHz();
    doc["flashBytes"] = ESP.getFlashChipSize();
    doc["psramBytes"] = ESP.getPsramSize();
    doc["heapFree"] = ESP.getFreeHeap();
    doc["psramFree"] = ESP.getFreePsram();
    doc["largestHeapBlock"] = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    nvs_stats_t storage{};
    if (nvs_get_stats(nullptr, &storage) == ESP_OK) {
      doc["nvsUsedEntries"] = storage.used_entries;
      doc["nvsFreeEntries"] = storage.free_entries;
      doc["nvsTotalEntries"] = storage.total_entries;
    }
    doc["storageError"] = config_.lastStorageError();
    doc["configStorageVersion"] = 2;
    doc["nvsLayoutKeysCollected"] = config_.collectedLayoutKeys();
    doc["wifiRssi"] = wifi_.rssi();
    doc["apiRequests"] = apiRequests_.load();
    doc["errors"] = apiErrors_.load();
    String body; serializeJson(doc, body);
    request->send(200, "application/json", body);
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/clear"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    message_.clear();
    logs_.add(LogCategory::API, LogLevel::INFO, "Display gewist");
    request->send(200, "application/json", "{\"ok\":true}");
  });
  server_.on(AsyncURIMatcher::exact("/api/v1/logs"), HTTP_GET, [this](AsyncWebServerRequest* request) { ++apiRequests_; request->send(200, "application/json", logs_.toJson()); });
  server_.on(AsyncURIMatcher::exact("/api/v1/restart"), HTTP_POST, [this](AsyncWebServerRequest* request) {
    ++apiRequests_;
    request->send(202, "application/json", "{\"ok\":true,\"restarting\":true}");
    otaRestartAt_ = millis() + 1000;
  });
  registerOta("/api/v1/ota/firmware", false);
  registerOta("/api/v1/ota/filesystem", true);
  if (LittleFS.begin(false)) {
    // Some ESPAsyncWebServer builds do not apply setDefaultFile() to the
    // bare root path. Keep both / and /index.html reliable on the device.
    server_.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
      request->send(LittleFS, "/index.html", "text/html");
    });
    server_.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");
  } else {
    server_.on("/", HTTP_GET, [](AsyncWebServerRequest* request) { request->send(503, "text/plain", "LittleFS portal niet beschikbaar"); });
  }
  server_.begin();
}

void ApiServer::update() {
  if (otaRestartAt_ != 0 && static_cast<int32_t>(millis() - otaRestartAt_) >= 0) {
    otaRestartAt_ = 0;
    ESP.restart();
  }
}

namespace {
bool otaAuthorized(AsyncWebServerRequest* request) {
  const String& key = request->header("X-Smart-Matrix-Token");
  const String expected = MATRIX_OTA_DIGEST;
  if (key.length() != 64 || expected.length() != 64) return false;
  unsigned char digest[32];
  if (mbedtls_sha256_ret(reinterpret_cast<const unsigned char*>(key.c_str()), key.length(), digest, 0) != 0) return false;
  static const char hex[] = "0123456789abcdef";
  uint8_t mismatch = 0;
  for (size_t i = 0; i < sizeof(digest); ++i) {
    mismatch |= expected[i*2] ^ hex[digest[i] >> 4];
    mismatch |= expected[i*2+1] ^ hex[digest[i] & 15];
  }
  return mismatch == 0;
}
}

void ApiServer::abortUpload(bool filesystem) {
  if (Update.isRunning()) Update.abort();
  if (filesystem) LittleFS.begin(false);
  upload_ = nullptr;
  complete_ = false;
}

void ApiServer::registerOta(const char* path, bool filesystem) {
  server_.on(AsyncURIMatcher::exact(path), HTTP_POST, [this, filesystem](AsyncWebServerRequest* request) {
    ++apiRequests_;
    if (!otaAuthorized(request)) {
      ++apiErrors_;
      request->send(403, "application/json", R"({"ok":false,"error":{"code":"OTA_AUTH"}})");
      return;
    }
    if (upload_ != request || !complete_ || !Update.end(false)) {
      if (upload_ == request) abortUpload(filesystem);
      ++apiErrors_;
      request->send(409, "application/json", R"({"ok":false,"error":{"code":"OTA_FAILED"}})");
      return;
    }
    upload_ = nullptr;
    otaRestartAt_ = millis() + 1500;
    request->send(200, "application/json", R"({"ok":true,"restarting":true})");
  }, [this, filesystem](AsyncWebServerRequest* request, const String&, size_t index, uint8_t* data, size_t len, bool final) {
    // All upload callbacks run on the AsyncTCP task. Authenticate before
    // unmounting LittleFS or writing any bytes, and accept one owner only.
    if (index == 0) {
      if (upload_ || otaRestartAt_ || !otaAuthorized(request) || message_.active()) return;
      const auto* part = filesystem
          ? esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr)
          : esp_ota_get_next_update_partition(nullptr);
      const long size = request->header("X-Matrix-Size").toInt();
      if (!part || size <= 0 || static_cast<size_t>(size) > part->size ||
          (filesystem && static_cast<size_t>(size) != part->size)) return;
      if (filesystem) LittleFS.end();
      if (!Update.begin(size, filesystem ? U_SPIFFS : U_FLASH)) {
        if (filesystem) LittleFS.begin(false);
        return;
      }
      received_ = 0;
      complete_ = false;
      upload_ = request;
      request->onDisconnect([this, request, filesystem]() {
        if (upload_ == request) abortUpload(filesystem);
      });
    }
    if (upload_ != request) return;
    if (complete_ || index != received_ || (len && Update.write(data, len) != len)) {
      abortUpload(filesystem);
      return;
    }
    received_ += len;
    complete_ = final && received_ == Update.size();
  });
}
