// eemacs::pictures — BMP, and ICO/CUR, whose pictures are BMPs without their
// file header (or whole PNGs).

#include "parts.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <vector>

namespace eemacs::pictures {

namespace {

/// A device-independent bitmap: its header, and where its parts are.
struct Dib {
    int w = 0, h = 0, bits = 0;
    std::uint32_t packing = 0;   // 0 none, 1 and 2 runs of 8 and 4 bits, 3 and 6 by masks
    bool top_down = false;
    std::size_t masks = 0, palette = 0, colours = 0, each = 4;   // `each` bytes a colour
    std::size_t pixels = 0;
};

/// `icon`: its height counts the mask under it.
[[nodiscard]] Dib dib_of(Bytes b, bool icon) {
    Dib d;
    const std::size_t head = le32(b, 0);
    if (head == 12) {
        d.w = static_cast<int>(le16(b, 4));
        d.h = static_cast<int>(le16(b, 6));
        d.bits = static_cast<int>(le16(b, 10));
        d.each = 3;
    } else if (head >= 40 && head <= 1024) {
        const auto h = static_cast<std::int32_t>(le32(b, 8));
        d.top_down = h < 0;
        const long long down = h < 0 ? -static_cast<long long>(h) : h;
        if (!fits(le32(b, 4), down)) return {};
        d.w = static_cast<int>(le32(b, 4));
        d.h = static_cast<int>(down);
        d.bits = static_cast<int>(le16(b, 14));
        d.packing = le32(b, 16);
        d.colours = le32(b, 32);
    } else return {};
    if (icon) d.h /= 2;
    const bool by_masks = d.packing == 3 || d.packing == 6;
    d.masks = by_masks ? 40 : 0;
    d.palette = head + (by_masks && head == 40 ? (d.packing == 6 ? 16u : 12u) : 0u);
    if (d.bits <= 8) d.colours = d.colours == 0 || d.colours > 256 ? std::size_t{1} << d.bits : d.colours;
    else if (d.colours > 256) d.colours = 0;
    d.pixels = d.palette + d.colours * d.each;
    const bool depth = d.bits == 1 || d.bits == 4 || d.bits == 8 || d.bits == 16 || d.bits == 24 || d.bits == 32;
    const bool packed = d.packing == 0 || (d.packing == 1 && d.bits == 8) || (d.packing == 2 && d.bits == 4) || (by_masks && (d.bits == 16 || d.bits == 32));
    if (!depth || !packed || !fits(d.w, d.h)) return {};
    return d;
}

/// Runs of colours, unpacked to a byte a pixel.
[[nodiscard]] std::vector<std::uint8_t> runs(Bytes in, const Dib& d) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(d.w) * static_cast<std::size_t>(d.h));
    int x = 0, y = 0;
    const auto put = [&](std::uint32_t c) {
        if (x < d.w && y < d.h) out[static_cast<std::size_t>(y) * static_cast<std::size_t>(d.w) + static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(c);
        ++x;
    };
    const bool half = d.bits == 4;
    for (std::size_t p = 0; p + 1 < in.size() && y < d.h;) {
        const std::uint32_t n = in[p], c = in[p + 1];
        p += 2;
        if (n > 0) {
            for (std::uint32_t i = 0; i < n; ++i) put(half ? (i % 2 == 0 ? c >> 4 : c & 15) : c);
        } else if (c == 0) { x = 0; ++y; }
        else if (c == 1) break;
        else if (c == 2) {
            x = std::min(x + static_cast<int>(at8(in, p)), d.w);
            y += static_cast<int>(at8(in, p + 1));
            p += 2;
        } else {
            for (std::uint32_t i = 0; i < c; ++i) put(half ? at8(in, p + i / 2) >> (i % 2 == 0 ? 4 : 0) & 15 : at8(in, p + i));
            p += ((half ? (c + 1) / 2 : c) + 1) / 2 * 2;
        }
        x = std::min(x, d.w);   // (no run grows it past what a number holds)
    }
    return out;
}

/// The part of a pixel under `mask`, as 0 to 255.
struct Channel {
    std::uint32_t mask = 0, most = 0;
    int from = 0;
    explicit Channel(std::uint32_t m) : mask(m), most(m == 0 ? 0 : m >> std::countr_zero(m)), from(m == 0 ? 0 : std::countr_zero(m)) {}
    [[nodiscard]] std::uint8_t of(std::uint32_t v) const {
        return most == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>((static_cast<std::uint64_t>((v & mask) >> from) * 255 + most / 2) / most);
    }
};

[[nodiscard]] Picture draw(Bytes b, const Dib& d, bool icon) {
    if (d.pixels >= b.size()) return {};
    Picture img = blank(d.w, d.h);
    if (!img.ok()) return img;
    const Bytes in = b.subspan(d.pixels);
    std::array<std::array<std::uint8_t, 4>, 256> palette{};
    for (std::size_t i = 0; i < 256; ++i) {
        const std::size_t at = d.palette + i * d.each;
        const auto c = [&](std::size_t k) { return static_cast<std::uint8_t>(i < d.colours ? at8(b, at + k) : 0); };
        palette[i] = {c(2), c(1), c(0), 255};
    }
    const bool run = d.packing == 1 || d.packing == 2;
    const std::vector<std::uint8_t> flat = run ? runs(in, d) : std::vector<std::uint8_t>{};
    const std::size_t w = static_cast<std::size_t>(d.w), stride = (w * static_cast<std::size_t>(d.bits) + 31) / 32 * 4;
    const bool masks = d.masks != 0, small = d.bits == 16;
    const Channel r(masks ? le32(b, d.masks) : small ? 0x7C00u : 0xFF0000u), g(masks ? le32(b, d.masks + 4) : small ? 0x3E0u : 0xFF00u),
        bl(masks ? le32(b, d.masks + 8) : small ? 0x1Fu : 0xFFu), a(masks && d.palette >= 56 ? le32(b, d.masks + 12) : d.bits == 32 && !masks ? 0xFF000000u : 0u);
    bool any_alpha = false;
    for (int y = 0; y < d.h; ++y) {
        std::uint8_t* out = &img.rgba[static_cast<std::size_t>(d.top_down ? y : d.h - 1 - y) * w * 4];
        const std::size_t row = static_cast<std::size_t>(y) * stride;
        if (!run && row >= in.size()) break;   // cut short
        for (std::size_t x = 0; x < w; ++x, out += 4) {
            if (d.bits <= 8) {
                const auto n = static_cast<std::size_t>(d.bits);
                const std::size_t i = run ? flat[static_cast<std::size_t>(y) * w + x] : at8(in, row + x * n / 8) >> (8 - n - x * n % 8) & ((1u << n) - 1);
                std::copy_n(palette[i].data(), 4, out);
            } else if (d.bits == 24) {
                for (std::size_t c = 0; c < 3; ++c) out[c] = static_cast<std::uint8_t>(at8(in, row + x * 3 + 2 - c));
                out[3] = 255;
            } else {
                const std::uint32_t v = small ? le16(in, row + x * 2) : le32(in, row + x * 4);
                out[0] = r.of(v);
                out[1] = g.of(v);
                out[2] = bl.of(v);
                out[3] = a.of(v);
                any_alpha = any_alpha || out[3] != 0;
            }
        }
    }
    if (d.bits >= 16 && d.bits != 24 && !any_alpha)   // the fourth byte means nothing in most
        for (std::size_t i = 3; i < img.rgba.size(); i += 4) img.rgba[i] = 255;
    if (icon && !any_alpha) {   // a bit for each pixel that is not there
        const std::size_t from = static_cast<std::size_t>(d.h) * stride, across = (w + 31) / 32 * 4;
        for (std::size_t y = 0; y < static_cast<std::size_t>(d.h); ++y)
            for (std::size_t x = 0; x < w; ++x)
                if ((at8(in, from + y * across + x / 8) >> (7 - x % 8) & 1) != 0) img.rgba[((static_cast<std::size_t>(d.h) - 1 - y) * w + x) * 4 + 3] = 0;
    }
    return img;
}

/// The largest picture in an icon, with the most colours.
[[nodiscard]] Bytes largest(Bytes b) {
    std::size_t best = 0, at = 0, len = 0;
    for (std::size_t i = 0; i < le16(b, 4); ++i) {
        const std::size_t e = 6 + i * 16;
        if (e + 16 > b.size()) break;
        const std::size_t w = b[e] == 0 ? 256 : b[e], h = b[e + 1] == 0 ? 256 : b[e + 1], from = le32(b, e + 12);
        const std::size_t depth = le16(b, 2) == 1 ? std::min<std::size_t>(le16(b, e + 6), 32) : 0;   // (in a cursor it is where it points)
        if (from >= b.size() || w * h * 64 + depth < best) continue;
        best = w * h * 64 + depth;
        at = from;
        len = std::min<std::size_t>(le32(b, e + 8), b.size() - from);
    }
    return b.subspan(at, len);
}

} // namespace

Size bmp_size(Bytes b) {
    const Dib d = b.size() > 18 ? dib_of(b.subspan(14), false) : Dib{};
    return sized(d.w, d.h);
}

Picture bmp(Bytes b) {
    if (b.size() < 18) return {};
    const Bytes in = b.subspan(14);
    Dib d = dib_of(in, false);
    if (d.w == 0) return {};
    if (const std::size_t at = le32(b, 10); at >= 14 + d.palette && at < b.size()) d.pixels = at - 14;
    return draw(in, d, false);
}

bool is_ico(Bytes b) {
    // (nothing names it: two numbers, and entries that have to make sense)
    return b.size() >= 22 && le16(b, 0) == 0 && (le16(b, 2) == 1 || le16(b, 2) == 2) && le16(b, 4) > 0 && b[9] == 0 && le32(b, 14) > 0 && le32(b, 18) >= 22;
}

Size ico_size(Bytes b) {
    if (!is_ico(b)) return std::nullopt;
    const Bytes in = largest(b);
    if (at8(in, 0) == 0x89) return png_size(in);
    const Dib d = dib_of(in, true);
    return sized(d.w, d.h);
}

Picture ico(Bytes b) {
    if (!is_ico(b)) return {};
    const Bytes in = largest(b);
    if (at8(in, 0) == 0x89) return png(in);
    const Dib d = dib_of(in, true);
    return d.w == 0 ? Picture{} : draw(in, d, true);
}

} // namespace eemacs::pictures
