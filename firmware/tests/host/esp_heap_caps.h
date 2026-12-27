#pragma once
#include <cstdlib>

constexpr int MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2;
inline bool failExternal = false;
inline unsigned externalAttempts = 0, internalAttempts = 0;
inline void* heap_caps_malloc(size_t size, int caps) {
  if (caps & MALLOC_CAP_SPIRAM) { ++externalAttempts; if (failExternal) return nullptr; }
  else ++internalAttempts;
  return std::malloc(size);
}
inline void* heap_caps_realloc(void* memory, size_t size, int caps) {
  if (caps & MALLOC_CAP_SPIRAM) { ++externalAttempts; if (failExternal) return nullptr; }
  else ++internalAttempts;
  return std::realloc(memory, size);
}
inline void heap_caps_free(void* memory) { std::free(memory); }
