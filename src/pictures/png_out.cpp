// eemacs::pictures — a PNG written: a copy, a picture for the clipboard, a small one kept.

#include "parts.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace eemacs::pictures {

namespace {

using File = std::vector<std::uint8_t>;

[[nodiscard]] std::uint32_t crc(Bytes b) {
    static constexpr auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t c = ~0u;
    for (const std::uint8_t x : b) c = table[(c ^ x) & 255] ^ (c >> 8);
    return ~c;
}

void put32(File& f, std::uint32_t v) { for (const int s : {24, 16, 8, 0}) f.push_back(static_cast<std::uint8_t>(v >> s)); }

void chunk(File& f, std::string_view name, Bytes body) {
    put32(f, static_cast<std::uint32_t>(body.size()));
    const std::size_t from = f.size();
    f.insert(f.end(), name.begin(), name.end());
    f.insert(f.end(), body.begin(), body.end());
    put32(f, crc(Bytes(f).subspan(from)));
}

/// zlib's own form without its work: for where there is no zlib.
[[nodiscard]] File stored(Bytes b) {
    File f{0x78, 0x01};
    std::uint32_t lo = 1, hi = 0;
    for (std::size_t at = 0; at < b.size() || at == 0;) {
        const std::size_t n = std::min<std::size_t>(65535, b.size() - at);
        f.push_back(at + n == b.size());
        for (const std::size_t v : {n, n ^ 0xFFFF}) f.push_back(static_cast<std::uint8_t>(v)), f.push_back(static_cast<std::uint8_t>(v >> 8));
        for (const std::uint8_t x : b.subspan(at, n)) f.push_back(x), lo = (lo + x) % 65521, hi = (hi + lo) % 65521;
        at += n;
        if (n == 0) break;
    }
    put32(f, hi << 16 | lo);
    return f;
}

} // namespace

std::vector<std::uint8_t> png_of(const Picture& p) {
    if (!p.ok()) return {};
    bool solid = true;
    for (std::size_t i = 3; i < p.rgba.size() && solid; i += 4) solid = p.rgba[i] == 255;
    const std::size_t of = solid ? 3 : 4, n = static_cast<std::size_t>(p.w) * of, rows = static_cast<std::size_t>(p.h);
    File raw((n + 1) * rows), above(n), row(n), up(n), sub(n);
    for (std::size_t y = 0; y < rows; ++y) {
        const std::uint8_t* in = &p.rgba[y * static_cast<std::size_t>(p.w) * 4];
        for (std::size_t x = 0; x < static_cast<std::size_t>(p.w); ++x) std::memcpy(&row[x * of], in + x * 4, of);
        // what differs least from the pixel before or the row above packs best
        std::size_t less_up = 0, less_sub = 0;
        for (std::size_t x = 0; x < n; ++x) {
            up[x] = static_cast<std::uint8_t>(row[x] - above[x]);
            sub[x] = static_cast<std::uint8_t>(row[x] - (x < of ? 0 : row[x - of]));
            less_up += static_cast<std::size_t>(std::abs(static_cast<std::int8_t>(up[x])));
            less_sub += static_cast<std::size_t>(std::abs(static_cast<std::int8_t>(sub[x])));
        }
        std::uint8_t* out = &raw[y * (n + 1)];
        *out = less_up < less_sub ? 2 : 1;
        std::memcpy(out + 1, (*out == 2 ? up : sub).data(), n);
        std::swap(row, above);
    }
    File packed = squeezed(raw);
    if (packed.empty()) packed = stored(raw);
    File f{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, head;
    put32(head, static_cast<std::uint32_t>(p.w));
    put32(head, static_cast<std::uint32_t>(p.h));
    for (const int v : {8, solid ? 2 : 6, 0, 0, 0}) head.push_back(static_cast<std::uint8_t>(v));
    chunk(f, "IHDR", head);
    chunk(f, "IDAT", packed);
    chunk(f, "IEND", {});
    return f;
}

} // namespace eemacs::pictures
