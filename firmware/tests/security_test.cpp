#include "api_security.h"
#include "config_manager.h"
#include <cassert>
#include <iostream>

int main() {
  store.clear();
  ApiSecurity app;
  app.begin();
  assert(app.state().healthy && !app.state().required && !app.state().configured);
  assert(!app.configure("", true));
  assert(!app.configure("short", true));
  const std::string first(64, 'a'), second(64, 'b');
  assert(app.configure(first, false));
  assert(app.state().configured && !app.state().required);
  assert(store.size() == 1 && store.count("authcfg"));
  ApiSecurity reload;
  reload.begin();
  assert(reload.state().healthy && reload.digest() == first && !reload.state().required);
  assert(reload.configure("", true));
  ApiSecurity enabled;
  enabled.begin();
  assert(enabled.state().required && enabled.digest() == first);
  const auto saved = store;
  failKey = "authcfg";
  assert(!enabled.configure(second, false));
  assert(enabled.state().required && enabled.digest() == first && store == saved);
  failKey.clear();
  assert(enabled.configure(second, true));
  ApiSecurity rotated;
  rotated.begin();
  assert(rotated.digest() == second && rotated.state().required);
  ConfigManager config;
  config.begin();
  const auto authRecord = store["authcfg"];
  assert(config.saveJson(R"({"security":{"required":false}})"));
  assert(store["authcfg"] == authRecord);
  assert(config.reset());
  assert(store["authcfg"] == authRecord);
  store["authcfg"] = "broken";
  ApiSecurity corrupt;
  corrupt.begin();
  assert(!corrupt.state().healthy && corrupt.state().required);
  assert(corrupt.configure(first, false));
  assert(corrupt.state().healthy && !corrupt.state().required);

  using namespace ApiAccess;
  assert(knownHost("192.168.0.169:80", "192.168.0.169", "matrix", false));
  assert(knownHost("MATRIX.local", "192.168.0.169", "matrix", false));
  assert(knownHost("matrix", "192.168.0.169", "matrix", false));
  assert(knownHost("192.168.4.1", "192.168.0.169", "matrix", true));
  assert(!knownHost("192.168.4.1", "192.168.0.169", "matrix", false));
  assert(!knownHost("evil.test", "192.168.0.169", "matrix", false));
  assert(!knownHost("", "192.168.0.169", "matrix", false));
  assert(sameOrigin("", "matrix.local"));
  assert(sameOrigin("http://MATRIX.local", "matrix.local:80"));
  assert(sameOrigin("https://matrix.local:443", "matrix.local"));
  assert(sameOrigin("http://192.168.0.169", "192.168.0.169"));
  for (const auto& origin : {"null", "http://evil.test", "http://matrix.local.evil.test", "http://matrix.local@evil.test", "http://matrix.local/", "http://matrix.local\\evil.test", "http://matrix.local:81"})
    assert(!sameOrigin(origin, "matrix.local"));
  const ApiSecurityState open{false, true, true}, secured{true, true, true}, broken{true, false, false};
  for (const auto& path : {"/api/v1/status", "/api/v1/config", "/api/v1/message", "/api/v1/wifi", "/api/v1/events", "/api/v1/layouts/show", "/api/v1/unknown"}) {
    for (bool read : {false, true}) {
      assert(decision(path, read, "", "matrix.local", false, false, open) == 200);
      assert(decision(path, read, "", "matrix.local", false, true, secured) == 401);
      assert(decision(path, read, "", "matrix.local", true, false, secured) == 200);
      assert(decision(path, read, "http://evil.test", "matrix.local", true, true, open) == 403);
      assert(decision(path, read, "", "matrix.local", true, true, broken) == 401);
    }
  }
  assert(decision("/api/v1/security", true, "", "matrix.local", false, false, broken) == 200);
  assert(decision("/api/v1/security", false, "", "matrix.local", true, false, secured) == 403);
  assert(decision("/api/v1/security", false, "", "matrix.local", false, true, broken) == 200);
  assert(decision("/api/v1/security/verify", true, "", "matrix.local", false, true, open) == 401);
  assert(decision("/api/v1/security/verify", true, "", "matrix.local", true, false, open) == 200);
  assert(decision("/api/v1/ota/firmware", false, "", "matrix.local", false, false, secured) == 200);
  assert(decision("/api/v1/ota/filesystem", false, "http://evil.test", "matrix.local", true, true, open) == 403);
  assert(decision("/", true, "", "matrix.local", false, false, secured) == 200);
  std::cout << "API policy, staged validation, recovery, failed storage, rotation and reload passed.\n";
}
