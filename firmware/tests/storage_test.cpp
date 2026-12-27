#include "config_manager.h"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
  JsonDocument original;
  if (argc > 1) {
    std::ifstream input(argv[1]);
    assert(!deserializeJson(original, input));
  } else {
    assert(!deserializeJson(original, R"({"display":{"enabled":true},"schemaVersion":4,"clock":{},"rules":[],"profiles":[],"layouts":[{"id":"saved","elements":[]}]})"));
  }
  auto layouts = original["layouts"].as<JsonArray>();
  assert(layouts.size() > 0);
  store["lcount"] = std::to_string(layouts.size());
  for (size_t i=0; i<layouts.size(); ++i) serializeJson(layouts[i],store["l"+std::to_string(i)]);
  original.remove("layouts");
  serializeJson(original,store["config"]);
  const auto legacy = store;
  ConfigManager app;
  app.begin();
  assert(store == legacy);
  const String before = app.json();
  JsonDocument document;
  assert(!deserializeJson(document,before));
  assert(document["layouts"].size()==std::stoul(store["lcount"]));
  const String add = R"({"id":"fixture","elements":[]})";
  for (auto key : {std::string("cfgblob"), "l"+std::string(store["lcount"])}) {
    failKey=key;
    assert(!app.saveLayout(add));
    assert(!app.lastStorageError().isEmpty());
    if (key == "cfgblob") assert(std::string(app.lastStorageError()).find("MOCK_WRITE_ERROR") != std::string::npos);
    assert(app.json()==before && store==legacy);
    ConfigManager retry;
    retry.begin();
    assert(retry.json()==before);
  }
  failKey.clear();
  assert(app.saveLayout(add));
  assert(store.count("cfgblob") && !store.count("config"));
  store["b0"] = "orphan";
  store["b31"] = "orphan";
  ConfigManager reboot;
  reboot.begin();
  assert(reboot.collectedLayoutKeys() == 2);
  assert(!store.count("b0") && !store.count("b31"));
  assert(reboot.json()==app.json());
  assert(reboot.saveLayout(R"({"id":"fixture","name":"Edited","elements":[]})"));
  ConfigManager replaced;
  replaced.begin();
  assert(replaced.json()==reboot.json());
  assert(replaced.saveJson(R"({"display":{"enabled":false}})"));
  const auto committedStore = store;
  const String committedJson = replaced.json();
  failKey = "cfgblob";
  assert(!replaced.saveJson(R"({"display":{"enabled":true}})"));
  assert(store == committedStore && replaced.json() == committedJson);
  ConfigManager failedBlobWrite;
  failedBlobWrite.begin();
  assert(failedBlobWrite.json() == committedJson);
  failKey.clear();
  assert(replaced.saveJson(before));
  ConfigManager restored;
  restored.begin();
  assert(restored.json()==before);
  std::cout << "Legacy boot, failed writes, append, update, reload and restore passed.\n";
}
