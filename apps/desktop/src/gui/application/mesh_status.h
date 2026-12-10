#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <ctime>
#include <iomanip>
#include <string>
#include <string_view>
#include <sstream>
#include <vector>
#include <nlohmann/json.hpp>

namespace mesh {
struct Peer {
    std::string name, ip;
    bool online = false;
    bool recent = false;
    bool known = true;
    std::string path;
    bool relayed = false;
    bool operator==(const Peer& other) const {
        return name == other.name && ip == other.ip && online == other.online &&
               recent == other.recent && known == other.known && path == other.path && relayed == other.relayed;
    }
};
struct Status {
    std::string state, auth_url;
    std::vector<Peer> peers;
    bool control_unreachable = false;
    bool have_node_key = false;

    bool initializing() const { return state == "NoState" || state == "Starting"; }

    // A slow control connection does not invalidate a saved identity.
    // Keep the enrollment escape hatch for a fresh, unconfigured backend.
    bool can_connect(bool delayed) const {
        return state == "NeedsLogin" || state == "Stopped" ||
            (initializing() && (!auth_url.empty() ||
              (!have_node_key && !control_unreachable && delayed)));
    }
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
// Tailscale can print a version warning before its JSON. Parse only a complete
// object, including the first login response while the process is still running.
inline nlohmann::json command_json(const std::string& output) {
    const auto begin = output.find('{');
    if (begin == std::string::npos) return nullptr;
    std::istringstream stream(output.substr(begin));
    nlohmann::json value;
    try { stream >> value; } catch (const nlohmann::json::exception&) { return nullptr; }
    return value.is_object() ? value : nlohmann::json(nullptr);
}
inline std::string login_output_url(const std::string& output) {
    const auto obj = command_json(output);
    if (!obj.is_object()) return {};
    const auto url = obj.find("AuthURL");
    if (url == obj.end() || !url->is_string()) return {};
    const auto& value = url->get_ref<const std::string&>();
    return login_url(value) ? value : std::string{};
}
inline std::string login_failure(const std::string& output) {
    if (output.find("Access is denied") != output.npos ||
        output.find("access denied") != output.npos ||
        output.find("permission denied") != output.npos)
        return "组网服务拒绝访问，请检查 Tailscale 的当前用户权限。";
    if (output.find("failed to connect") != output.npos ||
        output.find("not running") != output.npos)
        return "无法连接 Tailscale 服务，请修复安装或启动服务。";
    if (output.find("non-default flags") != output.npos)
        return "已有 Tailscale 配置与登录命令不兼容，请先在原 Tailscale 客户端完成登录。";
    if (output.find("timeout") != output.npos)
        return "连接 Tailscale 登录服务器超时，请重新连接。";
    return "Tailscale 登录命令失败，请重新连接。";
}
// A completed WireGuard handshake proves recent reachability, unlike an
// outbound attempt (Active). Tailscale timestamps include a timezone offset.
inline bool recent_handshake(const std::string& value, std::time_t now) {
    if (value.size() < 20 || value.compare(0, 4, "1970") < 0) return false;
    std::tm utc{};
    std::istringstream input(value);
    input >> std::get_time(&utc, "%Y-%m-%dT%H:%M:%S");
    if (input.fail() || input.tellg() != 19) return false;
    size_t pos = 19;
    if (value[pos] == '.') {
        auto end = value.find_first_not_of("0123456789", ++pos);
        if (end == pos || end == value.npos) return false;
        pos = end;
    }
    int offset = 0;
    if (value.substr(pos) != "Z") {
        if (value.size() != pos + 6 || (value[pos] != '+' && value[pos] != '-') ||
            value[pos+3] != ':') return false;
        auto pair = [&](size_t start) {
            auto a = value[start] - '0', b = value[start+1] - '0';
            return a >= 0 && a <= 9 && b >= 0 && b <= 9 ? 10*a+b : 99;
        };
        int hours = pair(pos+1), minutes = pair(pos+4);
        if (hours > 23 || minutes > 59) return false;
        offset = (value[pos] == '-' ? -1 : 1) * (hours*3600 + minutes*60);
    }
#ifdef _WIN32
    const auto stamp = _mkgmtime(&utc);
#else
    const auto stamp = timegm(&utc);
#endif
    const auto age = std::difftime(now, stamp) + offset;
    return stamp >= 0 && age >= 0 && age < 180;
}

inline Status parse(const std::string& bytes, std::time_t now = std::time(nullptr)) {
    auto data = command_json(bytes);
    Status out{data.at("BackendState").get<std::string>(), {}, {}};
    out.have_node_key = data.value("HaveNodeKey", false);
    // Do not display raw health strings: they can contain URLs and account details.
    if (data.contains("Health") && data["Health"].is_array()) {
        for (const auto& warning : data["Health"]) {
            if (!warning.is_string()) continue;
            const auto& text = warning.get_ref<const std::string&>();
            if (text.find("fetch control key") != std::string::npos ||
                text.find("controlplane.tailscale.com") != std::string::npos ||
                text.find("coordination server") != std::string::npos ||
                text.find("control server") != std::string::npos)
                out.control_unreachable = true;
        }
    }
    auto url = data.value("AuthURL", std::string{});
    if (login_url(url)) out.auth_url = url;
    if (out.state != "Running" || !data.contains("Peer") || !data["Peer"].is_object()) return out;
    for (const auto& p : data["Peer"]) {
        if (!p.is_object() || !p.contains("TailscaleIPs") ||
            !p["TailscaleIPs"].is_array()) continue;
        for (const auto& addr : p["TailscaleIPs"]) {
            if (!addr.is_string()) continue;
            const auto ip = addr.get<std::string>();
            if (!overlay_ipv4(ip)) continue;
            const auto name = p.value("HostName", std::string{});
            const bool known = p.contains("Online") && p["Online"].is_boolean();
            const bool online = known && p["Online"] == true;
            const bool recent = !online && p.contains("LastHandshake") && p["LastHandshake"].is_string() &&
                recent_handshake(p["LastHandshake"].get_ref<const std::string&>(), now);
            std::string path;
            // Relay alone is the home region, even for idle or direct peers.
            bool relayed = false;
            if (p.contains("Active") && p["Active"] == true) {
                auto present = [&](const char* key) {
                    return p.contains(key) && p[key].is_string() && p[key] != "";
                };
                if (present("CurAddr")) path = "直连";
                else if (present("PeerRelay")) path = "节点中继";
                else if (present("Relay")) path = "中继 " + p["Relay"].get<std::string>();
                relayed = !present("CurAddr") && (present("PeerRelay") || present("Relay"));
            }
            out.peers.push_back({name.empty() ? ip : name, ip, online, recent, known, path, relayed});
            break;
        }
    }
    std::sort(out.peers.begin(), out.peers.end(), [](const Peer& a, const Peer& b) {
        if (a.online != b.online) return a.online;
        if (a.recent != b.recent) return a.recent;
        return a.name != b.name ? a.name < b.name : a.ip < b.ip;
    });
    return out;
}
}
