#pragma once
#include <map>
#include <set>
#include <cstring>
#include "Arduino.h"
inline std::map<std::string,String> store;
inline std::string failKey;
inline std::set<std::string> blobKeys;
inline bool rejectStringWrites = false;
inline std::string corruptBlobKey;
class Preferences {
 public:
  bool begin(const char*,bool) {return true;}
  String getString(const char* key,const char* fallback) {return store.count(key) && !blobKeys.count(key) ? store[key] : String(fallback);}
  size_t getBytesLength(const char* key) {return store.count(key) && blobKeys.count(key) ? store[key].length() : 0;}
  size_t getBytes(const char* key, void* target, size_t size) {
    if (!store.count(key) || !blobKeys.count(key) || size < store[key].length()) return 0;
    std::memcpy(target, store[key].c_str(), store[key].length());
    return store[key].length();
  }
  uint8_t getUChar(const char* key,uint8_t fallback) {return store.count(key) ? std::stoi(store[key]) : fallback;}
  void putUChar(const char* key,uint8_t value) {store[key]=std::to_string(value);}
  void putString(const char* key,const String& value) {store[key]=value;}
  bool remove(const char* key) {blobKeys.erase(key); return store.erase(key) != 0;}
  bool isKey(const char* key) {return store.count(key);}
};
