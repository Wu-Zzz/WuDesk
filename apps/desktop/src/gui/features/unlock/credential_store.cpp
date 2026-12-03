#include "credential_store.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#ifdef __APPLE__
#include <Security/Security.h>
#elif defined(_WIN32)
#include <windows.h>
#include <wincred.h>
#endif

namespace crossdesk::unlock {
namespace {
constexpr char kService[] = "io.github.wu-zzz.wudesk.auto-unlock";
void Erase(std::string& value) {
  volatile char* bytes = value.empty() ? nullptr : value.data();
  for (size_t i = 0; i < value.size(); ++i) bytes[i] = 0;
  value.clear();
}
bool ValidCredential(const Credential& value) {
  return !value.secret.empty() && value.secret.size() <= 256 &&
      value.account.size() <= 256 &&
      value.secret.find_first_of("\r\n\t") == std::string::npos &&
      value.secret.find('\0') == std::string::npos &&
      value.account.find('\0') == std::string::npos;
}
// Store one atomic record. The account can be empty to use the active lock user.
std::string Encode(const Credential& value) {
  return value.account + '\0' + value.secret;
}
std::optional<Credential> Decode(const char* data, size_t size) {
  if (!data || size > 513) return {};
  const std::string_view bytes(data, size);
  const auto separator = bytes.find('\0');
  if (separator == bytes.npos) return {};
  Credential value{std::string(bytes.substr(0, separator)),
                   std::string(bytes.substr(separator + 1))};
  if (!ValidCredential(value)) return {};
  return value;
}
#ifdef __APPLE__
struct Query {
  CFMutableDictionaryRef value = nullptr;
  explicit Query(std::string_view fingerprint) {
    value = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                      &kCFTypeDictionaryValueCallBacks);
    auto account = CFStringCreateWithBytes(nullptr,
        reinterpret_cast<const UInt8*>(fingerprint.data()), fingerprint.size(),
        kCFStringEncodingUTF8, false);
    CFDictionarySetValue(value, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(value, kSecAttrService, CFSTR("io.github.wu-zzz.wudesk.auto-unlock"));
    CFDictionarySetValue(value, kSecAttrAccount, account);
    CFDictionarySetValue(value, kSecAttrSynchronizable, kCFBooleanFalse);
    CFRelease(account);
  }
  ~Query() { CFRelease(value); }
};
#endif
}  // namespace

bool ValidDeviceKey(std::string_view key) {
  return key.size() == 64 && std::all_of(key.begin(), key.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
  });
}
Credential::Credential(std::string account_value, std::string secret_value)
    : account(std::move(account_value)), secret(std::move(secret_value)) {}
Credential::Credential(Credential&& other)
    : account(std::move(other.account)), secret(other.secret) {
  Erase(other.secret);
}
Credential& Credential::operator=(Credential&& other) {
  if (this != &other) {
    Erase(secret);
    account = std::move(other.account);
    secret = other.secret;
    Erase(other.secret);
  }
  return *this;
}
Credential::~Credential() { Erase(secret); }

bool Save(std::string_view key, const Credential& credential) {
  if (!ValidDeviceKey(key) || !ValidCredential(credential)) return false;
  auto record = Encode(credential);
  bool saved = false;
#ifdef __APPLE__
  Query query(key);
  auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(record.data()), record.size());
  auto changes = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
  CFDictionarySetValue(changes, kSecValueData, data);
  auto status = SecItemUpdate(query.value, changes);
  if (status == errSecItemNotFound) {
    CFDictionarySetValue(query.value, kSecValueData, data);
    CFDictionarySetValue(query.value, kSecAttrAccessible, kSecAttrAccessibleWhenUnlockedThisDeviceOnly);
    status = SecItemAdd(query.value, nullptr);
  }
  saved = status == errSecSuccess;
  CFRelease(changes);
  CFRelease(data);
#elif defined(_WIN32)
  const std::string target = std::string(kService) + "/" + std::string(key);
  CREDENTIALA item{};
  item.Type = CRED_TYPE_GENERIC;
  item.TargetName = const_cast<char*>(target.c_str());
  item.CredentialBlob = reinterpret_cast<LPBYTE>(record.data());
  item.CredentialBlobSize = static_cast<DWORD>(record.size());
  item.Persist = CRED_PERSIST_LOCAL_MACHINE;
  saved = CredWriteA(&item, 0) != FALSE;
#endif
  Erase(record);
  return saved;
}

std::optional<Credential> Load(std::string_view key) {
  if (!ValidDeviceKey(key)) return {};
#ifdef __APPLE__
  Query query(key);
  CFDictionarySetValue(query.value, kSecReturnData, kCFBooleanTrue);
  CFDictionarySetValue(query.value, kSecMatchLimit, kSecMatchLimitOne);
  CFTypeRef result = nullptr;
  if (SecItemCopyMatching(query.value, &result) != errSecSuccess) return {};
  std::optional<Credential> value;
  if (CFGetTypeID(result) == CFDataGetTypeID()) {
    auto data = static_cast<CFDataRef>(result);
    value = Decode(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), CFDataGetLength(data));
  }
  CFRelease(result);
  return value;
#elif defined(_WIN32)
  const std::string target = std::string(kService) + "/" + std::string(key);
  PCREDENTIALA item = nullptr;
  if (!CredReadA(target.c_str(), CRED_TYPE_GENERIC, 0, &item)) return {};
  auto value = Decode(reinterpret_cast<const char*>(item->CredentialBlob), item->CredentialBlobSize);
  SecureZeroMemory(item->CredentialBlob, item->CredentialBlobSize);
  CredFree(item);
  return value;
#else
  return {};
#endif
}

bool Remove(std::string_view key) {
  if (!ValidDeviceKey(key)) return false;
#ifdef __APPLE__
  Query query(key);
  const auto status = SecItemDelete(query.value);
  return status == errSecSuccess || status == errSecItemNotFound;
#elif defined(_WIN32)
  const std::string target = std::string(kService) + "/" + std::string(key);
  return CredDeleteA(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
#else
  return false;
#endif
}
}  // namespace crossdesk::unlock
