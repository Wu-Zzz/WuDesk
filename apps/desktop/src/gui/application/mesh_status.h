#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <string>
#include <string_view>
#include <vector>
#include <nlohmann/json.hpp>

namespace mesh {
struct Peer {
    std::string name, ip;
    bool operator==(const Peer& other) const { return name == other.name && ip == other.ip; }
};
struct Status {
    std::string state, auth_url;
    std::vector<Peer> peers;
};
inline bool overlay_ipv4(std::string_view ip) {
    std::array<int, 4> bytes{};
    for (size_t i = 0; i < bytes.size(); ++i) {
        auto end = ip.find('.');
        if ((end == ip.npos) != (i == 3)) return false;
        auto part = ip.substr(0, end);
        if (part.empty() || part.size() > 3 || (part.size() > 1 && part.front() == '0')) return false;
        auto parsed = std::from_chars(part.data(), part.data() + part.size(), bytes[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != part.data() + part.size() ||
            bytes[i] < 0 || bytes[i] > 255) return false;
        if (i < 3) ip.remove_prefix(end + 1);
    }
    return bytes[0] == 100 && bytes[1] >= 64 && bytes[1] < 128;
}
inline bool login_url(std::string_view url) {
    constexpr std::string_view origin = "https://login.tailscale.com/";
    return url.substr(0, origin.size()) == origin &&
           url.find_first_of(" \r\n\t\\") == url.npos;
}
// up --json prints a complete JSON object followed by a newline before waiting
// for browser authentication. Its final status is a separate JSON document.
inline std::string login_output_url(const std::string& output) {
    auto end = output.find("}\n");
    if (end == std::string::npos) end = output.find("}\r\n");
    if (end == std::string::npos) return {};
    auto obj = nlohmann::json::parse(output.begin(), output.begin() + end + 1, nullptr, false);
    if (!obj.is_object()) return {};
    auto url = obj.find("AuthURL");
    if (url == obj.end() || !url->is_string()) return {};
    const auto& value = url->get_ref<const std::string&>();
    return login_url(value) ? value : std::string{};
}
inline Status parse(const std::string& bytes) {
    auto data = nlohmann::json::parse(bytes);
    Status out{data.at("BackendState").get<std::string>(), {}, {}};
    auto url = data.value("AuthURL", std::string{});
    if (login_url(url)) out.auth_url = url;
    if (out.state != "Running" || !data.contains("Peer") || !data["Peer"].is_object()) return out;
    for (const auto& p : data["Peer"]) {
        if (!p.is_object() || !p.value("Online", false) || !p.contains("TailscaleIPs") ||
            !p["TailscaleIPs"].is_array()) continue;
        for (const auto& addr : p["TailscaleIPs"]) {
            if (!addr.is_string()) continue;
            const auto ip = addr.get<std::string>();
            if (!overlay_ipv4(ip)) continue;
            const auto name = p.value("HostName", std::string{});
            out.peers.push_back({name.empty() ? ip : name, ip});
            break;
        }
    }
    std::sort(out.peers.begin(), out.peers.end(), [](const Peer& a, const Peer& b) {
        return a.name != b.name ? a.name < b.name : a.ip < b.ip;
    });
    return out;
}
}
