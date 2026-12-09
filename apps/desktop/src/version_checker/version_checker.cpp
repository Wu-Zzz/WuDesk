/*
 * @Author: DI JUNKUN
 * @Date: 2025-11-11
 * Copyright (c) 2025 by DI JUNKUN, All Rights Reserved.
 */

#include "version_checker.h"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "rd_log.h"
#include "linux_update_download.h"
#ifndef __OHOS__
#include "updater/update_core.h"
#include "updater/update_platform.h"
#include "updater/update_network.h"
#endif

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace crossdesk {

namespace {

void LogHttpError(const httplib::Result& result) {
  LOG_WARN("Failed to fetch version.json: error={}, message={}",
           static_cast<int>(result.error()), httplib::to_string(result.error()));
  // The 0.22 header used on Win32 has neither the version-number macro
  // nor the per-request OpenSSL diagnostics.
#if defined(CPPHTTPLIB_OPENSSL_SUPPORT) && defined(CPPHTTPLIB_VERSION_NUM)
  LOG_WARN("version.json SSL error={}, OpenSSL error={}", result.ssl_error(),
           result.ssl_openssl_error());
#endif
}

#if defined(CPPHTTPLIB_OPENSSL_SUPPORT) && defined(__linux__)
bool PathExists(const std::string& path) {
  if (path.empty()) {
    return false;
  }

  std::error_code ec;
  return std::filesystem::exists(path, ec);
}

std::string GetEnvPathIfExists(const char* key) {
  const char* value = std::getenv(key);
  if (!value) {
    return "";
  }

  const std::string path = value;
  return PathExists(path) ? path : "";
}

std::string FindFirstExistingPath(
    const std::vector<std::string>& candidates) {
  for (const auto& candidate : candidates) {
    if (PathExists(candidate)) {
      return candidate;
    }
  }
  return "";
}

void ConfigureLinuxCaCerts(httplib::Client* cli) {
  const std::string ca_file = [&]() {
    const std::string env_path = GetEnvPathIfExists("SSL_CERT_FILE");
    if (!env_path.empty()) {
      return env_path;
    }

    return FindFirstExistingPath({
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/cert.pem",
        "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
    });
  }();

  const std::string ca_dir = [&]() {
    const std::string env_path = GetEnvPathIfExists("SSL_CERT_DIR");
    if (!env_path.empty()) {
      return env_path;
    }

    return FindFirstExistingPath({
        "/etc/ssl/certs",
        "/etc/pki/tls/certs",
        "/etc/openssl/certs",
    });
  }();

  if (ca_file.empty() && ca_dir.empty()) {
    LOG_WARN("No Linux CA bundle found for version.json request; relying on OpenSSL defaults");
    return;
  }

  cli->set_ca_cert_path(ca_file, ca_dir);
  LOG_DEBUG("Configured version.json TLS CA bundle: file={}, dir={}",
            ca_file.empty() ? "<none>" : ca_file,
            ca_dir.empty() ? "<none>" : ca_dir);
}
#endif

constexpr char kManifestPath[] = "/Wu-Zzz/WuDesk/releases/latest/download/mesh-version.json";

UpdateCheckResult ParseManifest(const std::string& body) {
  try {
    const auto manifest = nlohmann::json::parse(body);
    auto info = ParseVersionInfo(manifest);
    if (info) {
      info->download_url = "https://github.com/Wu-Zzz/WuDesk/releases/latest";
#if (defined(__APPLE__) || defined(_WIN32)) && !CROSSDESK_PORTABLE
      // Offer in-app installation only for the exact version shown in the UI.
      // An unsigned or invalid entry must keep manual download available.
      const auto platform = updater::PlatformKey(updater::ExecutablePath());
      const auto envelope = updater::SignedDownload(body, platform);
      if (!envelope.empty()) {
        try {
          const auto artifact = updater::VerifyEnvelope(
              envelope, updater::PublicKey(), platform, updater::BuildVersion());
          if (artifact.version == info->version) info->update_envelope = envelope;
        } catch (const std::exception&) {
          LOG_WARN("WuDesk package metadata did not pass verification");
        }
      }
#endif
      LOG_INFO("Fetched version.json: latest_version={}, releaseDate={}, patch={}",
               info->version, info->release_date, info->patch);
      return std::move(*info);
    }
    LOG_WARN("version.json does not contain a valid version");
  } catch (const std::exception& e) {
    LOG_WARN("Failed to parse version.json: {}", e.what());
  }
  return UpdateCheckError::Failed;
}

}  // namespace

UpdateCheckResult CheckUpdateViaProxy(const HttpProxyRoute& proxy) {
  if (!proxy.valid) return UpdateCheckError::Failed;
  if (proxy.url.empty()) return CheckUpdate();
  std::string body;
  const auto result = GetViaProxy(proxy, std::string("https://") + kUpdateServerHost + kManifestPath,
      true, 15, [&](const char* bytes, size_t n) {
        if (n > 1024 * 1024 - body.size()) return false;
        body.append(bytes, n);
        return true;
      });
  if (result.ok) return ParseManifest(body);
  LOG_WARN("Proxied version check failed: CONNECT={} HTTP={}", result.connect_status, result.status);
  return result.certificate_error ? UpdateCheckError::CertificateVerification : UpdateCheckError::Failed;
}

UpdateCheckResult CheckUpdate() {
  const auto origin = std::string("https://") + kUpdateServerHost;
  httplib::Client cli(origin);
#if defined(__APPLE__)
  updater::ConfigureUpdateNetwork(cli, origin.c_str());
#endif

  cli.set_connection_timeout(5);
  cli.set_read_timeout(5);
  cli.set_write_timeout(5);
  const auto budget = std::chrono::seconds(15);
  cli.set_max_timeout(budget);
  cli.set_follow_location(true);

#if defined(CPPHTTPLIB_OPENSSL_SUPPORT) && defined(__linux__)
  ConfigureLinuxCaCerts(&cli);
#endif

  const auto deadline = std::chrono::steady_clock::now() + budget;
  auto res = cli.Get(kManifestPath);
  // A GitHub release redirect can drop the connection before returning headers.
  // Retry this idempotent GET once, within the original request budget.
  if (!res && res.error() == httplib::Error::Read) {
    const auto remaining = deadline - std::chrono::steady_clock::now();
    if (remaining >= std::chrono::seconds(1)) {
      cli.set_max_timeout(remaining);
      res = cli.Get(kManifestPath);
    }
  }
  if (res) {
    if (res->status == 200) {
      return ParseManifest(res->body);
    } else {
      LOG_WARN("Failed to fetch version.json: HTTP status={}", res->status);
    }
  } else {
    LogHttpError(res);
    if (res.error() == httplib::Error::SSLServerVerification ||
        res.error() == httplib::Error::SSLServerHostnameVerification) {
      return UpdateCheckError::CertificateVerification;
    }
  }
  return UpdateCheckError::Failed;
}

}  // namespace crossdesk
