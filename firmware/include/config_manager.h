#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <mutex>

class ConfigManager {
public:
  static constexpr uint8_t CURRENT_SCHEMA_VERSION = 4;

  void begin();
  String json() const;
  bool saveJson(const String& json);
  bool saveLayout(const String& json);
  String lastStorageError() const;
  uint16_t collectedLayoutKeys() const;
  bool saveWifi(const String& ssid, const String& password, const String& hostname);
  String wifiSsid();
  String wifiPassword();
  String hostname();
  bool reset();

private:
  bool persistDocument(JsonDocument& document);

  mutable std::mutex mutex_;
  Preferences preferences_;
  String configJson_;
  String slots_;
  bool storageHealthy_ = true;
  uint16_t collectedLayoutKeys_ = 0;
  String lastStorageError_;
};
