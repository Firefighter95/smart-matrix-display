#include "config_manager.h"
#include "restart_guard.h"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
  JsonDocument original;
  if (argc > 1) {
    std::ifstream input(argv[1]);
    assert(!deserializeJson(original, input));
  } else {
    assert(!deserializeJson(original, R"({"display":{"enabled":true},"schemaVersion":4,"clock":{},"rules":[],"profiles":[],"layouts":[{"id":"saved","elements":[]},{"id":"p2000-fire-p1","name":"P1","elements":[{"id":"bg","type":"filled_rectangle","backgroundColor":"#260000"},{"id":"border","type":"rectangle","x":4,"y":4,"width":120,"height":56,"properties":{"strokeWidth":3}},{"id":"priority","type":"dynamic_text","text":"{{priority}}","dataSource":{"type":"p2000","path":"priority"}}]},{"id":"p2000-fire-p2","name":"P2","elements":[{"id":"bg","type":"filled_rectangle","backgroundColor":"#211300"},{"id":"border","type":"rectangle","x":4,"y":4,"width":120,"height":56,"properties":{"strokeWidth":3}},{"id":"priority","type":"dynamic_text","text":"{{priority}}","dataSource":{"type":"p2000","path":"priority"}}]}]})"));
  }
  auto layouts = original["layouts"].as<JsonArray>();
  assert(layouts.size() > 0);
  store["lcount"] = std::to_string(layouts.size());
  for (size_t i=0; i<layouts.size(); ++i) serializeJson(layouts[i],store["l"+std::to_string(i)]);
  original.remove("layouts");
  serializeJson(original,store["config"]);
  const auto legacy = store;
  const auto legacyTypes = blobKeys;
  // Model the reported failure: large NVS string writes cannot fit, while
  // binary chunks can use free entries scattered across pages.
  rejectStringWrites = true;
  ConfigManager app;
  app.begin();
  assert(store == legacy);
  const String before = app.json();
  JsonDocument document;
  assert(!deserializeJson(document,before));
  assert(document["layouts"].size()==std::stoul(store["lcount"]));
  const String add = R"({"id":"fixture","elements":[]})";
  for (auto key : {std::string("cfgblob"), "x"+std::string(store["lcount"])}) {
    failKey=key;
    assert(!app.saveLayout(add));
    assert(!app.lastStorageError().isEmpty());
    if (key == "cfgblob") assert(std::string(app.lastStorageError()).find("MOCK_WRITE_ERROR") != std::string::npos);
    assert(app.json()==before && store==legacy && blobKeys==legacyTypes);
    ConfigManager retry;
    retry.begin();
    assert(retry.json()==before);
  }
  failKey.clear();
  assert(app.saveLayout(add));
  assert(store.count("cfgblob") && !store.count("config"));
  store["b0"] = "orphan";
  store["b31"] = "orphan";
  store["y0"] = "interrupted blob";
  blobKeys.insert("y0");
  ConfigManager reboot;
  reboot.begin();
  assert(reboot.collectedLayoutKeys() == 3);
  assert(!store.count("b0") && !store.count("b31") && !store.count("y0"));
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

  // Update the actual P1/P2 fixture without changing other layouts, text or
  // bindings. Each layout migrates independently; unchanged legacy keys stay.
  JsonDocument expected;
  assert(!deserializeJson(expected,before));
  for (const char* id : {"p2000-fire-p1", "p2000-fire-p2"}) {
    auto currentLayouts = expected["layouts"].as<JsonArray>();
    size_t index = 0;
    while (index < currentLayouts.size() && String(currentLayouts[index]["id"] | "") != String(id)) ++index;
    assert(index < currentLayouts.size());
    JsonDocument styled;
    styled.set(currentLayouts[index]);
    for (JsonObject item : styled["elements"].as<JsonArray>()) {
      const String elementId = item["id"] | "";
      if (elementId == String("bg") || elementId == String("background")) item["backgroundColor"] = "#000000";
      if (elementId == String("border")) {
        item["x"] = 1; item["y"] = 1; item["width"] = 126; item["height"] = 62;
        item["properties"]["strokeWidth"] = 2;
        item["color"] = String(id) == String("p2000-fire-p1") ? "#FF0000" : "#FF8C00";
      }
    }
    String payload;
    serializeJson(styled,payload);
    const auto committed = store;
    const auto committedTypes = blobKeys;
    const String prior = restored.json();
    for (const auto& key : {"x"+std::to_string(index), std::string("cfgblob")}) {
      failKey=key;
      assert(!restored.saveLayout(payload));
      assert(restored.json()==prior && store==committed && blobKeys==committedTypes);
      ConfigManager failed;
      failed.begin();
      assert(failed.json()==prior);
    }
    failKey.clear();
    corruptBlobKey="x"+std::to_string(index);
    assert(!restored.saveLayout(payload));
    assert(restored.json()==prior && store==committed && blobKeys==committedTypes);
    corruptBlobKey.clear();
    assert(restored.saveLayout(payload));
    currentLayouts[index].set(styled.as<JsonObjectConst>());
    String wanted;
    serializeJson(expected,wanted);
    assert(restored.json()==wanted);
    assert(blobKeys.count("x"+std::to_string(index)) && !store.count("l"+std::to_string(index)));
    ConfigManager migrated;
    migrated.begin();
    assert(migrated.json()==wanted);
  }
  const auto mixed = store;
  const auto mixedTypes = blobKeys;
  JsonDocument root;
  assert(!deserializeJson(root,store["cfgblob"]));
  const String map=root["_slots"] | "";
  assert(map[0]=='l');

  // Missing/corrupt active blobs and invalid maps must block writes without
  // collecting recovery copies or falling back to an older configuration.
  for (const char* badMap : {"z", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"}) {
    JsonDocument bad;
    assert(!deserializeJson(bad,mixed.at("cfgblob")));
    bad["_slots"]=badMap;
    serializeJson(bad,store["cfgblob"]);
    const auto corrupt=store;
    ConfigManager invalid;
    invalid.begin();
    assert(!invalid.saveLayout(add) && store==corrupt);
    store=mixed;
    blobKeys=mixedTypes;
  }
  size_t active=0;
  while (active<map.length() && map[active]!='x') ++active;
  assert(active<map.length());
  const auto key="x"+std::to_string(active), alternate="y"+std::to_string(active);
  store[alternate]=store[key]; blobKeys.insert(alternate);
  store[key]="broken JSON";
  const auto corrupt=store;
  ConfigManager invalid;
  invalid.begin();
  assert(!invalid.saveLayout(add) && store==corrupt && store.count(alternate));
  store=mixed; blobKeys=mixedTypes;
  ConfigManager finalReload;
  finalReload.begin();
  assert(finalReload.json()==restored.json());

  // Blobs are also readable beyond the legacy NVS string size limit.
  JsonDocument large;
  large["id"]="large-layout";
  large["elements"][0]["text"]=std::string(5000,'Q');
  String largeJson;
  serializeJson(large,largeJson);
  assert(finalReload.saveLayout(largeJson));
  ConfigManager largeReload;
  largeReload.begin();
  assert(largeReload.json()==finalReload.json());
  assert(largeReload.saveJson(restored.json()));
  ConfigManager removed;
  removed.begin();
  assert(removed.json()==restored.json());

  assert(!matrix::restartDue(100,0,false));
  assert(!matrix::restartDue(100,101,false));
  assert(matrix::restartDue(101,101,false));
  assert(!matrix::restartDue(102,101,true));
  assert(matrix::restartDue(103,101,false));
  assert(matrix::restartDue(2,0xfffffffeu,false));
  assert(!matrix::restartDue(0xfffffffeu,2,false));
  std::cout << "Legacy strings, blob migration, failed writes/readback, mixed reload, P1/P2 preservation and alarm-safe restart passed.\n";
}
