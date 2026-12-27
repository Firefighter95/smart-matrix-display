#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <mutex>
#include "event_queue.h"
#include "config_manager.h"
#include "display_manager.h"
#include "layout_renderer.h"
#include "time_manager.h"
#include "wifi_manager.h"
#include "weather_screen.h"

class MessageScreen {
public:
  MessageScreen(DisplayManager& display, ConfigManager& config, TimeManager& time, WifiManager& wifi, WeatherScreen& weather)
      : display_(display), config_(config), renderer_(display, time, wifi, weather) {}
  void begin();
  void update();
  void clear();
  void skip();
  bool cancel(const String& id);
  bool updateSensors(const String& id, JsonObjectConst values);
  bool showMessage(const String& json, String* result = nullptr);
  bool showEvent(const String& json, String* result = nullptr);
  bool active() const;
  void addStatus(JsonDocument& status) const;
  String historyJson() const;
  String diagnosticsJson() const;

private:
  bool show(const String& json, bool event, String* result);
  void render();

  DisplayManager& display_;
  ConfigManager& config_;
  LayoutRenderer renderer_;
  mutable std::mutex mutex_;
  matrix::EventQueue queue_;
  uint32_t sequence_ = 0;
  String lastRenderedId_;
  DisplayMode idleMode_ = DisplayMode::CLOCK;
  uint32_t lastRenderAt_ = 0;
};
