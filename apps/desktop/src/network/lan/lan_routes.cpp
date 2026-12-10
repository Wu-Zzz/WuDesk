#include <asio.hpp>
#include <asio/ssl.hpp>
#include "lan_routes.h"
#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace crossdesk::routes {
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
constexpr int kSlowMs = 200;

bool IsId(const std::string& s) {
  return s.size() == 9 && s.find_first_not_of("0123456789") == s.npos;
}
Profile Normalize(const Profile& p) {
  Profile result{Canonical(p.local), Canonical(p.tail), p.id};
  if (!result.multiple() || Classify(result.tail) != Kind::Tail ||
      (!p.local.empty() && Classify(result.local) != Kind::Local) ||
      (!p.id.empty() && !IsId(p.id)))
    throw std::invalid_argument("Invalid route");
  return result;
}
std::vector<Profile> Read(const std::string& book) {
  std::vector<Profile> profiles;
  if (book.empty()) return profiles;
  const auto data = Json::parse(book);
  if (!data.is_array()) throw std::invalid_argument("Invalid route list");
  for (const auto& row : data)
    profiles.push_back(Normalize({row.at("local"),row.at("tail"),row.at("id")}));
  return profiles;
}
std::string Pin(const Pins& pins, const std::string& key) {
  auto it = pins.find(key);
  return it != pins.end() && lan::ValidFingerprint(it->second) ? it->second : "";
}

// Time TCP establishment separately from TLS. A bare open port or another
// computer with the same private address must not count as the remembered host.
Choice Probe(const std::string& target, const std::string& pin, int timeout_ms) {
  const auto [host, port] = lan::ParseEndpoint(target);
  asio::io_context io;
  asio::ssl::context tls(asio::ssl::context::tls_client);
  asio::ssl::stream<asio::ip::tcp::socket> stream(io,tls);
  asio::steady_timer timeout(io,std::chrono::milliseconds(timeout_ms));
  Choice result;
  auto& socket = stream.next_layer();
  const auto start = Clock::now();
  timeout.async_wait([&](std::error_code ec) {
    if (!ec) { std::error_code ignored; socket.close(ignored); }
  });
  socket.async_connect({asio::ip::make_address_v4(host),static_cast<unsigned short>(port)},
      [&](std::error_code ec) {
        if (ec) { timeout.cancel(); return; }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
        stream.async_handshake(asio::ssl::stream_base::client, [&,ms](std::error_code error) {
          timeout.cancel();
          if (error) return;
          auto* cert = SSL_get0_peer_certificate(stream.native_handle());
          if (!lan::VerifyLanCertificate(cert)) return;
          const auto key = lan::CertificateFingerprint(cert);
          if (lan::ValidFingerprint(key) && (pin.empty() || key == pin))
            result = {target, static_cast<int>(ms), key};
        });
      });
  io.run();
  return result;
}
}  // namespace

Kind Classify(const std::string& endpoint) {
  try {
    const auto ip = asio::ip::make_address_v4(lan::ParseEndpoint(endpoint).first).to_uint();
    if ((ip >> 22) == (0x64400000u >> 22)) return Kind::Tail;
    if ((ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8)
      return Kind::Local;
  } catch (const std::exception&) {}
  return Kind::Other;
}
std::string Canonical(const std::string& input) {
  if (input.empty() || IsId(input)) return input;
  auto [address,port] = lan::ParseEndpoint(input);
  return lan::FormatEndpoint(address,port);
}
std::vector<std::string> LinkedIds(const std::string& book) {
  std::vector<std::string> ids;
  for (const auto& profile : Read(book))
    if (!profile.id.empty()) ids.push_back(profile.id);
  return ids;
}
Profile Find(const std::string& book, const std::string& target, const Pins& pins) {
  const auto key = Canonical(target);
  Profile profile;
  if (Classify(key) == Kind::Local) profile.local = key;
  if (Classify(key) == Kind::Tail) profile.tail = key;
  if (IsId(key)) profile.id = key;
  const auto profiles = Read(book);
  for (const auto& p : profiles)
    if (p.contains(key)) { profile = p; break; }
  // Only infer a second IP from a unique matching certificate. Never infer an
  // ID from a hostname, display alias, similar password or Tailscale name.
  const auto pin = Pin(pins, profile.tail.empty() ? profile.local : profile.tail);
  if (!pin.empty() && (profile.tail.empty() || profile.local.empty())) {
    const auto wanted = profile.local.empty() ? Kind::Local : Kind::Tail;
    std::string match;
    for (const auto& [address,hash] : pins) {
      if (hash != pin || Classify(address) != wanted) continue;
      if (!match.empty()) return profile;
      match = address;
    }
    if (!match.empty()) {
      for (const auto& p : profiles) if (p.contains(match) && !p.contains(key)) {
        if (wanted == Kind::Tail && p.local.empty()) return {key,match,p.id};
        return profile;
      }
      (wanted == Kind::Local ? profile.local : profile.tail) = match;
    }
  }
  return profile;
}
std::string Edit(const std::string& book, const std::string& original, Profile p, bool remove) {
  Json data = Json::array();
  if (!remove) p = Normalize(p);
  const auto key = Canonical(original);
  if (remove && key.empty()) throw std::invalid_argument("No selection");
  auto append = [&](const Profile& item) {
    data.push_back({{"local",item.local},{"tail",item.tail},{"id",item.id}});
  };
  for (const auto& old : Read(book)) {
    if (old.contains(key)) continue;
    if (!remove && (old.contains(p.tail) || old.contains(p.local) || old.contains(p.id)))
      throw std::invalid_argument("Already linked");
    append(old);
  }
  if (!remove) append(p);
  return data.dump();
}
bool OnLink(const std::string& endpoint, const std::vector<lan::Interface>& interfaces) {
  if (Classify(endpoint) != Kind::Local) return false;
  const auto target = asio::ip::make_address_v4(lan::ParseEndpoint(endpoint).first).to_uint();
  bool linked = false;
  for (const auto& i : interfaces) {
    if (!i.prefix_length || i.prefix_length > 32 || i.kind == lan::InterfaceKind::Tailscale) continue;
    std::error_code ec;
    const auto local = asio::ip::make_address_v4(i.address,ec).to_uint();
    if (ec) continue;
    if (target == local) return false;
    const auto mask = 0xffffffffu << (32-i.prefix_length);
    if ((local & mask) == (target & mask)) linked = true;
  }
  return linked;
}
Choice Select(const Profile& p, const Pins& pins, bool allow_id, bool prefer_id_if_slow) {
  return Plan(p,pins,allow_id,prefer_id_if_slow,lan::LocalMulticastInterfaces(),Probe);
}
Choice Plan(const Profile& p, const Pins& pins, bool allow_id, bool prefer_id_if_slow,
            const std::vector<lan::Interface>& interfaces, const ProbeFn& probe) {
  if (!p.multiple()) return {};
  auto pin = Pin(pins,p.tail);
  const auto local_pin = Pin(pins,p.local);
  if (pin.empty()) pin = local_pin;
  if (!p.local.empty() && (local_pin.empty() || pin == local_pin) &&
      OnLink(p.local,interfaces)) {
    auto local = probe(p.local,pin,600);
    if (!local.target.empty()) return local;
  }
  // The first connection may wake Tailscale via DERP. Give it a second
  // opportunity before switching away from a working tunnel.
  auto tail = probe(p.tail,pin,2600);
  if (tail.target.empty() || tail.milliseconds >= kSlowMs) {
    auto warm = probe(p.tail,pin,1800);
    if (!warm.target.empty() && (tail.target.empty() || warm.milliseconds < tail.milliseconds))
      tail = warm;
  }
  if (allow_id && !p.id.empty()) {
    if (tail.target.empty()) return {p.id,-1,{}};
    // Keep the working tunnel as the default until the VPN itself confirms
    // a relay. Slow TCP alone is not evidence of a relayed connection.
    if (prefer_id_if_slow && tail.milliseconds >= kSlowMs)
      tail.alternate_id = p.id;
  }
  return tail;
}
}  // namespace crossdesk::routes
