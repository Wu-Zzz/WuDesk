#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace crossdesk::unlock {

// A credential belongs to an authenticated device key, never a reusable IP or ID.
bool ValidDeviceKey(std::string_view fingerprint);

struct Credential {
  std::string account;
  std::string secret;
  Credential(std::string account, std::string secret);
  Credential(const Credential&) = delete;
  Credential& operator=(const Credential&) = delete;
  Credential(Credential&& other);
  Credential& operator=(Credential&& other);
  ~Credential();
};

bool Save(std::string_view fingerprint, const Credential& credential);
std::optional<Credential> Load(std::string_view fingerprint);
bool Remove(std::string_view fingerprint);

}  // namespace crossdesk::unlock
