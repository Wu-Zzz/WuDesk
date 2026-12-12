#pragma once
#include "../../network/lan/lan_identity.h"
#include <charconv>
#include <cstdint>
#include <string_view>

namespace mesh {
inline bool private_v4(std::string_view s, uint32_t& result) {
    uint32_t ip = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const auto dot = s.find('.');
        if ((dot == s.npos) != (i == 3)) return false;
        const auto part = s.substr(0, dot);
        unsigned value = 0;
        const auto end = part.data() + part.size();
        const auto parsed = std::from_chars(part.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end || value > 255 ||
            (part.size() > 1 && part.front() == '0')) return false;
        ip = (ip << 8) | value;
        if (i < 3) s.remove_prefix(dot + 1);
    }
    result = ip;
    return (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8;
}

inline bool on_local_network(std::string_view target, const std::vector<crossdesk::lan::Interface>& interfaces) {
    uint32_t ip;
    if (!private_v4(target, ip)) return false;
    bool matched = false;
    for (const auto& iface : interfaces) {
        if (target == iface.address) return false;
        if (iface.kind != crossdesk::lan::InterfaceKind::Physical ||
            !iface.prefix_length || iface.prefix_length >= 32) continue;
        uint32_t local;
        if (private_v4(iface.address, local) && ((ip ^ local) >> (32 - iface.prefix_length)) == 0)
            matched = true;
    }
    return matched;
}
}  // namespace mesh
