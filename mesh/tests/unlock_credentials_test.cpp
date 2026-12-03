#include "credential_store.h"

#include <cassert>
#include <random>
#include <string>

namespace {
std::string DeviceKey() {
  std::random_device random;
  std::string result;
  constexpr char hex[] = "0123456789abcdef";
  for (int i = 0; i < 64; ++i) result += hex[random() & 15];
  return result;
}
struct TestRecord {
  std::string key = DeviceKey();
  ~TestRecord() { crossdesk::unlock::Remove(key); }
};
}
int main() {
  using namespace crossdesk::unlock;
  TestRecord device;
  Credential initial("test-account", "test-only-credential");
  assert(!Save("100.81.250.63", initial));
  assert(!Save("mypc", initial));
  assert(!Load(device.key));
  assert(Save(device.key, initial));
  auto value = Load(device.key);
  assert(value && value->account == initial.account && value->secret == initial.secret);
  assert(!Load(DeviceKey()));
  Credential replacement("test-account", "replacement-test-credential");
  assert(Save(device.key, replacement));
  value = Load(device.key);
  assert(value && value->secret == replacement.secret);
  assert(!Save(device.key, Credential("", "")));
  assert(!Save(device.key, Credential("", "line\nbreak")));
  value = Load(device.key);
  assert(value && value->secret == replacement.secret);
  assert(Remove(device.key));
  assert(!Load(device.key));
  assert(Remove(device.key));
}
