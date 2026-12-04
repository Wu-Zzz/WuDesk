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
// Tailscale can print a version warning before its JSON. Parse only a complete
// object, including the first login response while the process is still running.
inline nlohmann::json command_json(const std::string& output) {
    size_t begin = output.find('{');
    while (begin != std::string::npos) {
        auto end = output.find('}', begin);
        while (end != std::string::npos) {
            auto value = nlohmann::json::parse(output.begin() + begin, output.begin() + end + 1, nullptr, false);
            if (value.is_object()) return value;
            end = output.find('}', end + 1);
        }
        begin = output.find('{', begin + 1);
    }
    return nullptr;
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
        return "登录等待超时，请重试，或使用已复制的登录链接。";
    return "Tailscale 登录命令失败，请重试或使用登录链接。";
}
inline Status parse(const std::string& bytes) {
    auto data = command_json(bytes);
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
