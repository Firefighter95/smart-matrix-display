#include "api_security.h"
#include <nvs.h>

void ApiSecurity::begin() {
  std::lock_guard<std::mutex> lock(mutex_);
  state_ = {};
  digest_.clear();
  if (!preferences_.begin("smartmatrix", false)) {
    state_.healthy = false;
    state_.required = true;
    return;
  }
  if (!preferences_.isKey("authcfg")) return;
  char record[67];
  if (preferences_.getBytesLength("authcfg") != sizeof(record) ||
      preferences_.getBytes("authcfg", record, sizeof(record)) != sizeof(record) ||
      record[0] != '1' || (record[1] != '0' && record[1] != '1') || record[2] != ':') {
    state_.healthy = false;
    state_.required = true;
    return;
  }
  digest_.assign(record + 3, 64);
  state_.configured = ApiAccess::hexDigest(digest_);
  state_.healthy = state_.configured;
  state_.required = record[1] == '1' || !state_.healthy;
}

ApiSecurityState ApiSecurity::state() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}

std::string ApiSecurity::digest() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return digest_;
}

bool ApiSecurity::configure(const std::string& digest, bool required) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto next = digest.empty() ? digest_ : digest;
  if (!ApiAccess::hexDigest(next)) return false;
  const auto record = std::string(required ? "11:" : "10:") + next;
  nvs_handle_t handle;
  if (nvs_open("smartmatrix", NVS_READWRITE, &handle) != ESP_OK) return false;
  auto result = nvs_set_blob(handle, "authcfg", record.data(), record.size());
  if (result == ESP_OK) result = nvs_commit(handle);
  nvs_close(handle);
  if (result != ESP_OK) return false;
  digest_ = next;
  state_.configured = true;
  state_.healthy = true;
  state_.required = required;
  return true;
}
