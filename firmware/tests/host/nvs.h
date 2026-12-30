#pragma once
#include "Preferences.h"
using esp_err_t=int;
using nvs_handle_t=int;
constexpr int ESP_OK=0, NVS_READWRITE=1;
inline int nvs_open(const char*,int,int* h) {*h=1;return 0;}
inline int nvs_commit(int) {return 0;}
inline int nvs_set_str(int,const char* key,const char* value) {
  if(failKey==key || rejectStringWrites || blobKeys.count(key)) return 1;
  store[key]=value;
  return 0;
}
inline int nvs_set_blob(int,const char* key,const void* value,size_t length) {
  if(failKey==key) return 1;
  if(store.count(key) && !blobKeys.count(key)) return 1;
  store[key]=std::string(static_cast<const char*>(value),length);
  blobKeys.insert(key);
  if(corruptBlobKey==key) store[key]="corrupted write";
  return 0;
}
inline void nvs_close(int) {}
struct nvs_stats_t { size_t used_entries=0, free_entries=504, total_entries=504; };
inline int nvs_get_stats(const char*, nvs_stats_t*) {return 0;}
inline const char* esp_err_to_name(int) {return "MOCK_WRITE_ERROR";}
