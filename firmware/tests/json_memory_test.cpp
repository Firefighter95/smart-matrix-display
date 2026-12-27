#include "json_memory.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

int main() {
  auto* allocator = MatrixJsonAllocator::instance();
  failExternal = true;
  auto* memory = static_cast<char*>(allocator->allocate(32));
  assert(memory && externalAttempts && internalAttempts);
  std::memcpy(memory, "test", 5);
  failExternal = false;
  memory = static_cast<char*>(allocator->reallocate(memory, 64));
  assert(memory && std::strcmp(memory, "test") == 0);
  failExternal = true;
  memory = static_cast<char*>(allocator->reallocate(memory, 128));
  assert(memory && std::strcmp(memory, "test") == 0);
  assert(!allocator->reallocate(memory, 0));
  MatrixJsonDocument document;
  assert(!deserializeJson(document, R"({"layouts":[{"id":"fixture","elements":[]}]})"));
  std::string output;
  serializeJson(document, output);
  assert(output == R"({"layouts":[{"id":"fixture","elements":[]}]})");
  std::cout << "JSON allocation, fallback, reallocation and cleanup passed\n";
}
