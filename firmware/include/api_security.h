#pragma once

#include <Preferences.h>
#include <mutex>
#include <string>

struct ApiSecurityState {
  bool required = false;
  bool configured = false;
  bool healthy = true;
};

// Storage is separate from the exported display configuration. Credentials
// cannot be enabled, replaced or disabled by importing a layout/config backup.
class ApiSecurity {
public:
  void begin();
  ApiSecurityState state() const;
  std::string digest() const;
  bool configure(const std::string& digest, bool required);
private:
  mutable std::mutex mutex_;
  ApiSecurityState state_;
  std::string digest_;
  Preferences preferences_;
};

namespace ApiAccess {
inline bool hexDigest(const std::string& value) {
  if (value.size() != 64) return false;
  for (char c : value) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

inline std::string lower(std::string value) {
  for (char& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return value;
}

inline bool sameOrigin(const std::string& origin, const std::string& host) {
  if (origin.empty()) return true; // Non-browser clients such as Home Assistant.
  const auto canonical = lower(origin);
  const bool https = canonical.compare(0, 8, "https://") == 0;
  if (!https && canonical.compare(0, 7, "http://") != 0) return false;
  auto authority = canonical.substr(https ? 8 : 7);
  auto target = lower(host);
  if (authority.empty() || target.empty() || authority.find_first_of("/\\@?# \t\r\n") != std::string::npos) return false;
  const std::string port = https ? ":443" : ":80";
  for (auto* value : {&authority, &target}) {
    if (value->size() > port.size() && value->compare(value->size() - port.size(), port.size(), port) == 0)
      value->resize(value->size() - port.size());
  }
  return authority == target;
}

inline bool knownHost(const std::string& host, const std::string& ip,
                      const std::string& hostname, bool accessPoint) {
  auto target = lower(host);
  if (target.size() > 3 && target.compare(target.size() - 3, 3, ":80") == 0)
    target.resize(target.size() - 3);
  const auto name = lower(hostname);
  return (!ip.empty() && target == lower(ip)) ||
         (!name.empty() && (target == name || target == name + ".local")) ||
         (accessPoint && target == "192.168.4.1");
}

inline int decision(const std::string& path, bool read, const std::string& origin,
                    const std::string& host, bool tokenValid, bool adminValid,
                    const ApiSecurityState& state) {
  if (path.compare(0, 5, "/api/") != 0) return 200;
  if (!sameOrigin(origin, host)) return 403;
  if (path == "/api/v1/security") return read || adminValid ? 200 : 403;
  if (path == "/api/v1/security/verify") return state.healthy && tokenValid ? 200 : 401;
  // OTA retains its independent administrator credential and early upload guard.
  if (path == "/api/v1/ota/firmware" || path == "/api/v1/ota/filesystem") return 200;
  if (!state.healthy || (state.required && !tokenValid)) return 401;
  return 200;
}
} // namespace ApiAccess
