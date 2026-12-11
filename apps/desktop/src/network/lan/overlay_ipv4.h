#pragma once
#include <array>
#include <charconv>
#include <cstddef>
#include <string_view>

namespace mesh {
inline bool overlay_ipv4(std::string_view ip) {
    std::array<int, 4> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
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
}  // namespace mesh
