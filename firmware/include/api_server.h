#pragma once

#include <Arduino.h>
#include <atomic>
#include <ESPAsyncWebServer.h>
#include "config_manager.h"
#include "audio_manager.h"
#include "display_manager.h"
#include "log_manager.h"
#include "system_status.h"
#include "wifi_manager.h"
#include "time_manager.h"
#include "weather_screen.h"
#include "message_screen.h"
#include "api_security.h"

class ApiServer {
public:
  ApiServer(ConfigManager& config, AudioManager& audio, DisplayManager& display, LogManager& logs, WifiManager& wifi, TimeManager& time, WeatherScreen& weather, MessageScreen& message);
  void begin();
  void update();

private:
  AsyncWebServer server_{80};
  ConfigManager& config_;
  AudioManager& audio_;
  DisplayManager& display_;
  LogManager& logs_;
  WifiManager& wifi_;
  TimeManager& time_;
  WeatherScreen& weather_;
  MessageScreen& message_;
  SystemStatus status_;
  ApiSecurity security_;
  int requestAccess(AsyncWebServerRequest* request) const;
  String securityJson() const;
  std::atomic<uint32_t> otaRestartAt_{0};
  AsyncWebServerRequest* upload_ = nullptr;
  size_t received_ = 0;
  bool complete_ = false;
  void registerOta(const char* path, bool filesystem);
  void abortUpload(bool filesystem);
  std::atomic<uint32_t> apiRequests_{0}, apiErrors_{0};
};
