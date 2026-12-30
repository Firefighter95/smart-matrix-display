#include "config_manager.h"
#include <ArduinoJson.h>
#include <nvs.h>
#include "json_memory.h"

namespace {
const char* DEFAULT_CONFIG = R"json({"schemaVersion":4,"display":{"enabled":true,"brightness":25,"maxBrightness":100,"nightMode":true,"scheduleEnabled":true,"brightnessMode":"schedule","brightnessSchedule":[{"id":"morning","time":"07:00","brightness":45},{"id":"evening","time":"18:00","brightness":25},{"id":"late","time":"22:00","brightness":8},{"id":"midnight","time":"00:00","brightness":2}]},"clock":{"layout":"minimal","use24Hour":true,"showSeconds":false,"showDate":true,"timeColor":"#f4f7ff","dateColor":"#72e6a8","dividerColor":"#43506f","backgroundColor":"#000000","showStatusIndicator":true,"timezone":"Europe/Amsterdam"},"layouts":[],"rules":[],"profiles":[]})json";

esp_err_t writeNvsBlob(const char* key, const String& value) {
  nvs_handle_t handle;
  esp_err_t error = nvs_open("smartmatrix", NVS_READWRITE, &handle);
  if (error != ESP_OK) return error;
  error = nvs_set_blob(handle, key, value.c_str(), value.length());
  if (error == ESP_OK) error = nvs_commit(handle);
  nvs_close(handle);
  return error;
}

esp_err_t writeNvsConfig(const String& value) {
  return writeNvsBlob("cfgblob", value);
}

bool validSlots(const String& slots) {
  if (slots.length() > 32) return false;
  for (size_t i = 0; i < slots.length(); ++i)
    if (slots[i] != 'l' && slots[i] != 'b' && slots[i] != 'x' && slots[i] != 'y') return false;
  return true;
}

bool readLayout(Preferences& preferences, char bank, size_t index, String& value) {
  const String key = String(bank) + index;
  if (bank == 'l' || bank == 'b') {
    value = preferences.getString(key.c_str(), "");
    return !value.isEmpty();
  }
  if (bank != 'x' && bank != 'y') return false;
  const size_t length = preferences.getBytesLength(key.c_str());
  auto* bytes = length > 0 && length <= 65536 ?
      static_cast<char*>(MatrixJsonAllocator::instance()->allocate(length + 1)) : nullptr;
  if (!bytes) return false;
  const bool complete = preferences.getBytes(key.c_str(), bytes, length) == length;
  if (complete) {
    bytes[length] = '\0';
    value = String(bytes);
  }
  MatrixJsonAllocator::instance()->deallocate(bytes);
  return complete && value.length() == length;
}

void mergeJson(JsonVariant destination, JsonVariantConst source) {
  if (source.is<JsonObjectConst>()) {
    if (!destination.is<JsonObject>()) destination.to<JsonObject>();
    JsonObject target = destination.as<JsonObject>();
    for (JsonPairConst item : source.as<JsonObjectConst>()) {
      mergeJson(target[item.key()], item.value());
    }
    return;
  }
  destination.set(source);
}
}

void ConfigManager::begin() {
  std::lock_guard<std::mutex> lock(mutex_);
  preferences_.begin("smartmatrix", false);
  if (preferences_.isKey("cfgblob")) {
    const size_t length = preferences_.getBytesLength("cfgblob");
    auto* bytes = length > 0 && length <= 65536 ?
        static_cast<char*>(MatrixJsonAllocator::instance()->allocate(length + 1)) : nullptr;
    if (!bytes || preferences_.getBytes("cfgblob", bytes, length) != length) {
      MatrixJsonAllocator::instance()->deallocate(bytes);
      configJson_ = DEFAULT_CONFIG;
      storageHealthy_ = false;
      lastStorageError_ = "Basisconfiguratie kon niet worden gelezen.";
      return;
    }
    bytes[length] = '\0';
    configJson_ = String(bytes);
    MatrixJsonAllocator::instance()->deallocate(bytes);
  } else {
    configJson_ = preferences_.getString("config", DEFAULT_CONFIG);
  }
  if (configJson_.isEmpty()) configJson_ = DEFAULT_CONFIG;

  MatrixJsonDocument document;
  if (deserializeJson(document, configJson_) != DeserializationError::Ok || !document.is<JsonObject>()) {
    configJson_ = DEFAULT_CONFIG;
    storageHealthy_ = false;
    return;
  }
  bool storageMigration = false;
  // The slot map is committed in the same NVS value as the base settings.
  // Legacy devices use l0..l31. Do not migrate anything on a normal boot.
  const bool committed = document["_slots"].is<const char*>();
  if (!document["_slots"].isUnbound() && !committed) {
    storageHealthy_ = false;
    lastStorageError_ = "Opgeslagen layout-slotmap is ongeldig; opslag geblokkeerd.";
  }
  slots_ = document["_slots"] | "";
  document.remove("_slots");
  if (!committed) {
    const uint8_t count = preferences_.getUChar("lcount", 0);
    if (count > 32) storageHealthy_ = false;
    for (unsigned i = 0; i < count && i < 32; ++i) slots_ += 'l';
  }
  if (!validSlots(slots_)) {
    storageHealthy_ = false;
    lastStorageError_ = "Opgeslagen layout-slotmap is ongeldig; opslag geblokkeerd.";
  }
  if (committed || slots_.length()) {
    JsonArray storedLayouts = document["layouts"].to<JsonArray>();
    for (size_t index = 0; index < slots_.length(); ++index) {
      String storedLayout;
      MatrixJsonDocument layoutDocument;
      if (!readLayout(preferences_, slots_[index], index, storedLayout) ||
          deserializeJson(layoutDocument, storedLayout) != DeserializationError::Ok ||
          !layoutDocument.is<JsonObject>() || !storedLayouts.add(layoutDocument.as<JsonObjectConst>())) {
        storageHealthy_ = false;
        lastStorageError_ = "Opgeslagen layout kon niet worden gelezen; opslag geblokkeerd.";
      }
    }
  } else {
    // Compatibility with the first split-storage build, which used one
    // (potentially too large) NVS string for the complete layout array.
    const String storedLayouts = preferences_.getString("layouts", "");
    if (!storedLayouts.isEmpty()) {
      MatrixJsonDocument layoutsDocument;
      if (deserializeJson(layoutsDocument, storedLayouts) == DeserializationError::Ok && layoutsDocument.is<JsonArray>()) {
        document["layouts"] = layoutsDocument.as<JsonArrayConst>();
        storageMigration = true;
      }
    } else if (document["layouts"].is<JsonArray>() && !document["layouts"].isNull() && document["layouts"].size() > 0) {
      storageMigration = true;
    }
  }
  // A verified committed map is authoritative. Interrupted saves and older
  // versions can leave inactive layout slots occupying scarce NVS pages.
  if (committed && storageHealthy_ && slots_.length() <= 32) {
    for (size_t index = 0; index < 32; ++index) {
      for (const char bank : {'l', 'b', 'x', 'y'}) {
        if (index < slots_.length() && slots_[index] == bank) continue;
        const String key = String(bank) + index;
        if (preferences_.isKey(key.c_str()) && preferences_.remove(key.c_str())) ++collectedLayoutKeys_;
      }
    }
    if (preferences_.isKey("layouts") && preferences_.remove("layouts")) ++collectedLayoutKeys_;
  }
  // Older production builds could persist a partial top-level config when a
  // portal update arrived before the full schema was present. Restore missing
  // objects from the current defaults without overwriting user values.
  MatrixJsonDocument defaults;
  deserializeJson(defaults, DEFAULT_CONFIG);
  bool repaired = false;
  if (!document["display"].is<JsonObject>()) {
    document["display"] = defaults["display"];
    repaired = true;
  }
  if (!document["clock"].is<JsonObject>()) {
    document["clock"] = defaults["clock"];
    repaired = true;
  }
  if (!document["layouts"].is<JsonArray>()) {
    document["layouts"] = defaults["layouts"];
    repaired = true;
  }
  if (!document["rules"].is<JsonArray>()) {
    document["rules"] = defaults["rules"];
    repaired = true;
  }
  if (!document["profiles"].is<JsonArray>()) {
    document["profiles"] = defaults["profiles"];
    repaired = true;
  }
  const uint8_t storedVersion = document["schemaVersion"] | 1;
  if (storedVersion < CURRENT_SCHEMA_VERSION || repaired || storageMigration) {
    if (storedVersion < 4) {
      String background = document["clock"]["backgroundColor"] | "";
      background.toLowerCase();
      if (background == "#050915") document["clock"]["backgroundColor"] = "#000000";
    }
    document["schemaVersion"] = CURRENT_SCHEMA_VERSION;
    if (persistDocument(document)) return;
  }
  {
    String loaded;
    serializeJson(document, loaded);
    configJson_ = loaded;
  }
}

String ConfigManager::json() const { std::lock_guard<std::mutex> lock(mutex_); return configJson_; }

bool ConfigManager::saveJson(const String& json) {
  std::lock_guard<std::mutex> lock(mutex_);
  lastStorageError_ = "";
  MatrixJsonDocument patch;
  if (deserializeJson(patch, json) != DeserializationError::Ok || !patch.is<JsonObject>()) return false;
  MatrixJsonDocument document;
  if (deserializeJson(document, configJson_) != DeserializationError::Ok || !document.is<JsonObject>()) return false;
  for (JsonPair item : patch.as<JsonObject>()) {
    mergeJson(document[item.key()], item.value());
  }
  document["schemaVersion"] = CURRENT_SCHEMA_VERSION;
  return persistDocument(document);
}

bool ConfigManager::saveLayout(const String& json) {
  std::lock_guard<std::mutex> lock(mutex_);
  lastStorageError_ = "";
  MatrixJsonDocument layout;
  if (deserializeJson(layout, json) != DeserializationError::Ok || !layout.is<JsonObject>() ||
      !layout["id"].is<const char*>() || !layout["elements"].is<JsonArray>()) {
    lastStorageError_ = "Layout JSON ongeldig of onvoldoende geheugen.";
    return false;
  }

  MatrixJsonDocument document;
  if (deserializeJson(document, configJson_) != DeserializationError::Ok || !document.is<JsonObject>()) {
    lastStorageError_ = "Bestaande configuratie kon niet in geheugen worden geladen.";
    return false;
  }
  JsonArray layouts = document["layouts"].as<JsonArray>();
  if (layouts.isNull()) layouts = document["layouts"].to<JsonArray>();

  const String layoutId = layout["id"].as<String>();
  for (JsonObject existing : layouts) {
    if (String(existing["id"] | "") != layoutId) continue;
    existing.clear();
    existing.set(layout.as<JsonObjectConst>());
    return persistDocument(document);
  }

  layouts.add(layout.as<JsonObjectConst>());
  return persistDocument(document);
}

String ConfigManager::lastStorageError() const { std::lock_guard<std::mutex> lock(mutex_); return lastStorageError_; }
uint16_t ConfigManager::collectedLayoutKeys() const { std::lock_guard<std::mutex> lock(mutex_); return collectedLayoutKeys_; }

bool ConfigManager::persistDocument(JsonDocument& document) {
  JsonArrayConst layouts = document["layouts"].as<JsonArrayConst>();
  if (!layouts.isNull() && layouts.size() > 32) {
    lastStorageError_ = "Maximaal 32 opgeslagen layouts; verwijder eerst een layout.";
    return false;
  }
  if (!storageHealthy_ || layouts.isNull() || document.overflowed() ||
      !document["clock"].is<JsonObject>() || !document["display"].is<JsonObject>()) {
    lastStorageError_ = "Configuratie onvolledig, schrijven gestopt.";
    return false;
  }
  document.remove("_slots");
  String fullJson;
  serializeJson(document, fullJson);
  if (fullJson.length() != measureJson(document)) {
    lastStorageError_ = "Onvoldoende geheugen voor de configuratiekopie.";
    return false;
  }
  String next;
  if (!next.reserve(32)) return false;
  auto discard = [this](const String& from, const String& keep) {
    for (size_t i = 0; i < from.length(); ++i) {
      if (i < keep.length() && from[i] == keep[i]) continue;
      const String key = String(from[i]) + i;
      preferences_.remove(key.c_str());
    }
  };
  // Keep unchanged legacy strings in place. Modified layouts use blob banks
  // x/y so fragmented free entries can span pages. Never overwrite an active
  // key or change its NVS type before the final slot-map commit succeeds.
  for (size_t i = 0; i < layouts.size(); ++i) {
    String value;
    if (!layouts[i]["id"].is<const char*>() || !layouts[i]["elements"].is<JsonArrayConst>() ||
        serializeJson(layouts[i], value) != measureJson(layouts[i])) {
      discard(next, slots_);
      lastStorageError_ = "Layout ongeldig of onvoldoende geheugen.";
      return false;
    }
    const char previous = i < slots_.length() ? slots_[i] : 'b';
    if (i < slots_.length()) {
      String stored;
      if (!readLayout(preferences_, previous, i, stored)) {
        discard(next, slots_);
        lastStorageError_ = "Bestaande layout kon niet worden gelezen; opslag geblokkeerd.";
        return false;
      }
      if (stored == value) {
        next += previous;
        continue;
      }
    }
    const char target = previous == 'x' ? 'y' : 'x';
    next += target;
    const String key = String(target) + i;
    const esp_err_t layoutError = writeNvsBlob(key.c_str(), value);
    String verified;
    if (layoutError != ESP_OK || !readLayout(preferences_, target, i, verified) || verified != value) {
      discard(next, slots_);
      lastStorageError_ = layoutError != ESP_OK ?
          String("Layoutopslag mislukt (") + esp_err_to_name(layoutError) + "). Oude configuratie behouden." :
          String("Layout kon niet worden teruggelezen. Oude configuratie behouden.");
      return false;
    }
  }
  document.remove("layouts");
  document["_slots"] = next;
  String base;
  serializeJson(document, base);
  esp_err_t baseError = ESP_OK;
  const bool memoryError = document.overflowed() || base.length() != measureJson(document);
  MatrixJsonDocument previous;
  deserializeJson(previous, configJson_);
  previous.remove("layouts");
  previous["_slots"] = slots_;
  String previousBase;
  serializeJson(previous, previousBase);
  if (!memoryError && (!preferences_.isKey("cfgblob") || previousBase != base)) baseError = writeNvsConfig(base);
  if (memoryError || baseError != ESP_OK) {
    discard(next, slots_);
    nvs_stats_t stats{};
    nvs_get_stats(nullptr, &stats);
    lastStorageError_ = memoryError ? String("Onvoldoende geheugen voor de basisconfiguratie.") :
        String("Opslaan mislukt (") + esp_err_to_name(baseError) + ", vrije entries " + stats.free_entries + ")";
    deserializeJson(document, fullJson);
    return false;
  }
  discard(slots_, next);
  slots_ = std::move(next);
  configJson_ = std::move(fullJson);
  // The committed blob is now authoritative. Drop the legacy base only after
  // the new map has been committed, so failed migration retains the old root.
  if (preferences_.isKey("config")) preferences_.remove("config");
  // Best effort compatibility with pre-slot firmware for append-only changes.
  if (preferences_.getUChar("lcount", 0) != slots_.length()) preferences_.putUChar("lcount", slots_.length());
  if (preferences_.isKey("layouts")) preferences_.remove("layouts");
  return true;
}

bool ConfigManager::saveWifi(const String& ssid, const String& password, const String& hostname) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (ssid.length() > 32 || password.length() > 63 || hostname.length() > 32) return false;
  preferences_.putString("wifi_ssid", ssid);
  preferences_.putString("wifi_pass", password);
  preferences_.putString("hostname", hostname.isEmpty() ? "smartmatrix" : hostname);
  return true;
}

String ConfigManager::wifiSsid() { std::lock_guard<std::mutex> lock(mutex_); return preferences_.getString("wifi_ssid", ""); }
String ConfigManager::wifiPassword() { std::lock_guard<std::mutex> lock(mutex_); return preferences_.getString("wifi_pass", ""); }
String ConfigManager::hostname() { std::lock_guard<std::mutex> lock(mutex_); return preferences_.getString("hostname", "smartmatrix"); }

bool ConfigManager::reset() {
  std::lock_guard<std::mutex> lock(mutex_);
  preferences_.remove("config");
  preferences_.remove("cfgblob");
  preferences_.remove("layouts");
  for (size_t index = 0; index < slots_.length(); ++index) {
    const String key = String(slots_[index]) + index;
    preferences_.remove(key.c_str());
  }
  slots_ = "";
  storageHealthy_ = true;
  preferences_.remove("lcount");
  preferences_.remove("wifi_ssid");
  preferences_.remove("wifi_pass");
  preferences_.remove("hostname");
  configJson_ = DEFAULT_CONFIG;
  return true;
}
