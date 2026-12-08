// Compile with update_core.cpp and app_version.cpp. Use an isolated test key
// or a signed release manifest, never the release private key.
#include "updater/update_core.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>

using namespace crossdesk::updater;

template <typename F> void MustReject(F verify) {
  try { verify(); } catch (const std::exception&) { return; }
  throw std::runtime_error("Invalid update accepted");
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const fs::path directory(argv[1]);
  const auto manifest = ReadText(directory / "mesh-version.json");
  const auto version = nlohmann::json::parse(manifest).at("version").get<std::string>();
  for (const std::string platform : {"windows-x64", "macos-arm64"}) {
    const auto envelope = SignedDownload(manifest, platform);
    const auto item = VerifyEnvelope(envelope, PublicKey(), platform, argv[2]);
    if (item.version != version || DownloadUrl(manifest, platform, version) != item.url)
      throw std::runtime_error("Version or URL mismatch");
    VerifyPackage(directory / item.filename, item);
    MustReject([&] { VerifyEnvelope(envelope, PublicKey(), platform, version); });
    MustReject([&] { VerifyEnvelope(envelope, PublicKey(), platform, "999.0.0"); });
    MustReject([&] { VerifyEnvelope(envelope, PublicKey(), "wrong-platform", argv[2]); });
    MustReject([&] { VerifyEnvelope(envelope, std::string(64, '0'), platform, argv[2]); });
    auto tampered = nlohmann::json::parse(envelope);
    tampered["payload"] = tampered.at("payload").get<std::string>() + " ";
    MustReject([&] { VerifyEnvelope(tampered.dump(), PublicKey(), platform, argv[2]); });
    MustReject([&] { VerifyPackage(directory / "mesh-version.json", item); });
    auto bad = item;
    bad.sha256[0] = bad.sha256[0] == 'a' ? 'b' : 'a';
    MustReject([&] { VerifyPackage(directory / item.filename, bad); });
    std::cout << platform << " signature, package and rejection checks passed\n";
  }
}
