#pragma once

#include <ArduinoJson.h>
#include <cstdlib>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
#endif

// Prefer external RAM for large configuration trees. Internal RAM remains
// available for WiFi, flash operations and DMA.
class MatrixJsonAllocator : public ArduinoJson::Allocator {
public:
  void* allocate(size_t size) override {
#ifdef ARDUINO_ARCH_ESP32
    void* memory = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return memory ? memory : heap_caps_malloc(size, MALLOC_CAP_8BIT);
#else
    return std::malloc(size);
#endif
  }
  void deallocate(void* memory) override {
#ifdef ARDUINO_ARCH_ESP32
    heap_caps_free(memory);
#else
    std::free(memory);
#endif
  }
  void* reallocate(void* memory, size_t size) override {
    if (!size) { deallocate(memory); return nullptr; }
#ifdef ARDUINO_ARCH_ESP32
    void* updated = heap_caps_realloc(memory, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return updated ? updated : heap_caps_realloc(memory, size, MALLOC_CAP_8BIT);
#else
    return std::realloc(memory, size);
#endif
  }
  static MatrixJsonAllocator* instance() {
    static MatrixJsonAllocator allocator;
    return &allocator;
  }
};

class MatrixJsonDocument : public JsonDocument {
public:
  MatrixJsonDocument() : JsonDocument(MatrixJsonAllocator::instance()) {}
};
