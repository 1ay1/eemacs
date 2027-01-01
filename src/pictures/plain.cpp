// eemacs::pictures — the formats Emacs's own Lisp draws with: XPM, XBM, and
// PBM, PGM and PPM.

#include "colours.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <string>
#include <vector>

namespace eemacs::pictures {

std::optional<Rgba> colour_of(std::string_view c) {
    const auto hex = [](char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; };
    if (c.starts_with('#') && (c.size() - 1) % 3 == 0 && c.size() > 3) {
        const std::size_t n = (c.size() - 1) / 3;
        std::array<std::uint8_t, 3> v{};
        for (std::size_t k = 0; k < 3; ++k) {
            const int hi = hex(c[1 + k * n]), lo = n > 1 ? hex(c[2 + k * n]) : hi;
            if (hi < 0 || lo < 0) return std::nullopt;
            v[k] = static_cast<std::uint8_t>(hi * 16 + lo);
        }
        return Rgba{v[0], v[1], v[2], 255};
    }
    std::string low;
    for (const char ch : c.substr(0, 64)) if (ch != ' ') low += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
    static const std::map<std::string, Rgba, std::less<>> names{
        {"none", {}}, {"black", {0, 0, 0, 255}}, {"white", {255, 255, 255, 255}}, {"red", {255, 0, 0, 255}}, {"green", {0, 255, 0, 255}},
        {"blue", {0, 0, 255, 255}}, {"yellow", {255, 255, 0, 255}}, {"cyan", {0, 255, 255, 255}}, {"magenta", {255, 0, 255, 255}},
        {"gray", {190, 190, 190, 255}}, {"grey", {190, 190, 190, 255}}, {"orange", {255, 165, 0, 255}}, {"brown", {165, 42, 42, 255}},
        {"darkgreen", {0, 100, 0, 255}}, {"darkblue", {0, 0, 139, 255}}, {"navy", {0, 0, 128, 255}}, {"gold", {255, 215, 0, 255}},
        {"lightgray", {211, 211, 211, 255}}, {"lightgrey", {211, 211, 211, 255}}, {"darkgray", {169, 169, 169, 255}}};
    if (const auto it = names.find(low); it != names.end()) return it->second;
    if ((low.starts_with("gray") || low.starts_with("grey")) && low.size() > 4) {   // gray0 .. gray100
        int n = 0;
        for (const char ch : low.substr(4)) if (ch >= '0' && ch <= '9') n = std::min(n * 10 + (ch - '0'), 100); else return std::nullopt;
        const auto v = static_cast<std::uint8_t>(n * 255 / 100);
        return Rgba{v, v, v, 255};
    }
    return std::nullopt;
}

namespace {

void put(Picture& p, std::size_t n, Rgba c) {
    p.rgba[n * 4] = c.r;
    p.rgba[n * 4 + 1] = c.g;
    p.rgba[n * 4 + 2] = c.b;
    p.rgba[n * 4 + 3] = c.a;
}

/// The strings of an XPM, in order: its size, its colours, its rows.
[[nodiscard]] std::vector<std::string_view> xpm_strings(std::string_view b, std::size_t most) {
    std::vector<std::string_view> out;
    for (std::size_t i = 0; i < b.size() && out.size() < most;) {
        if (b.substr(i, 2) == "/*") {
            const auto e = b.find("*/", i + 2);
            if (e == std::string_view::npos) break;
            i = e + 2;
            continue;
        }
        if (b[i] != '"') { ++i; continue; }
        const auto e = b.find('"', i + 1);
        if (e == std::string_view::npos) break;
        out.push_back(b.substr(i + 1, e - i - 1));
        i = e + 1;
    }
    return out;
}

/// The numbers at the start of `s`.
[[nodiscard]] std::vector<int> numbers(std::string_view s, std::size_t most) {
    std::vector<int> out;
    for (std::size_t i = 0; i < s.size() && out.size() < most;) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        std::size_t j = i;
        int n = 0;
        while (j < s.size() && s[j] >= '0' && s[j] <= '9' && n < 1000000) n = n * 10 + (s[j++] - '0');
        if (j == i) break;
        out.push_back(n);
        i = j;
    }
    return out;
}

/// The colour of an XPM's line: KEY COLOUR pairs, "c" in colour, "C" what
/// :color-symbols said (it wins), "g", "m".
[[nodiscard]] Rgba xpm_colour(std::string_view l) {
    const auto rank_of = [](std::string_view s) { return s == "C" ? 5 : s == "c" ? 4 : s == "g" ? 3 : s == "g4" ? 2 : s == "m" ? 1 : s == "s" ? 0 : -1; };
    std::vector<std::string_view> words;
    for (std::size_t k = 0; k < l.size();) {
        while (k < l.size() && (l[k] == ' ' || l[k] == '\t')) ++k;
        std::size_t e = k;
        while (e < l.size() && l[e] != ' ' && l[e] != '\t') ++e;
        if (e > k) words.push_back(l.substr(k, e - k));
        k = e;
    }
    std::string best;
    int rank = 0;
    for (std::size_t k = 0; k < words.size();) {
        const int r = rank_of(words[k]);
        std::string val;
        for (++k; k < words.size() && (val.empty() || rank_of(words[k]) < 0); ++k) val += (val.empty() ? "" : " ") + std::string(words[k]);
        if (r > rank) { best = val; rank = r; }
    }
    return colour_of(best).value_or(Rgba{128, 128, 128, 255});
}

/// PBM, PGM and PPM: P1..P6.
struct Pnm { int kind = 0, w = 0, h = 0, max = 1; std::size_t at = 0; };
[[nodiscard]] std::optional<int> pnm_number(std::string_view b, std::size_t& i) {
    for (;;) {
        while (i < b.size() && (b[i] == ' ' || b[i] == '\n' || b[i] == '\r' || b[i] == '\t')) ++i;
        if (i >= b.size() || b[i] != '#') break;
        while (i < b.size() && b[i] != '\n') ++i;
    }
    if (i >= b.size() || b[i] < '0' || b[i] > '9') return std::nullopt;
    int n = 0;
    while (i < b.size() && b[i] >= '0' && b[i] <= '9' && n < 100'000'000) n = n * 10 + (b[i++] - '0');
    return n;
}
[[nodiscard]] Pnm pnm_head(std::string_view b) {
    Pnm p;
    if (b.size() < 3 || b[0] != 'P' || b[1] < '1' || b[1] > '6') return p;
    std::size_t i = 2;
    const auto w = pnm_number(b, i), h = pnm_number(b, i);
    if (!w || !h || !fits(*w, *h)) return p;
    const int kind = b[1] - '0';
    if (kind != 1 && kind != 4) {
        const auto m = pnm_number(b, i);
        if (!m || *m < 1 || *m > 65535) return p;
        p.max = *m;
    }
    p.kind = kind;
    p.w = *w;
    p.h = *h;
    p.at = i + 1;   // one white space, then the pixels
    return p;
}

} // namespace

Size xpm_size(Bytes b) {
    const auto head = xpm_strings(text(b), 1);
    const auto n = head.empty() ? std::vector<int>{} : numbers(head[0], 4);
    return n.size() == 4 ? sized(n[0], n[1]) : std::nullopt;
}

Picture xpm(Bytes b) {
    const auto head = xpm_strings(text(b), 1);
    const auto n = head.empty() ? std::vector<int>{} : numbers(head[0], 4);
    if (n.size() < 4 || !fits(n[0], n[1]) || n[2] < 1 || n[2] > 65536 || n[3] < 1 || n[3] > 8) return {};
    const auto w = static_cast<std::size_t>(n[0]), h = static_cast<std::size_t>(n[1]), colours = static_cast<std::size_t>(n[2]),
               each = static_cast<std::size_t>(n[3]);
    const auto all = xpm_strings(text(b), 1 + colours + h);
    if (all.size() < 1 + colours + h) return {};
    std::map<std::string_view, Rgba> table;
    for (std::size_t i = 0; i < colours; ++i) {
        const std::string_view l = all[1 + i];
        if (l.size() < each) return {};
        table[l.substr(0, each)] = xpm_colour(l.substr(each));
    }
    Picture p = blank(n[0], n[1]);
    for (std::size_t y = 0; y < h; ++y) {
        const std::string_view row = all[1 + colours + y];
        for (std::size_t x = 0; x < w && (x + 1) * each <= row.size(); ++x)
            if (const auto it = table.find(row.substr(x * each, each)); it != table.end()) put(p, y * w + x, it->second);
    }
    return p;
}

Size xbm_size(Bytes b) {   // "#define NAME_width 16" ...
    const auto of = [&](std::string_view what) {
        const auto at = text(b).find(what);
        const auto n = at == std::string_view::npos ? std::vector<int>{} : numbers(text(b).substr(at + what.size(), 24), 1);
        return n.empty() ? 0 : n[0];
    };
    return sized(of("_width"), of("_height"));
}

Picture xbm(Bytes b, const Inks& inks) {
    const std::string_view s = text(b);
    const auto open = s.find('{');
    const Size size = xbm_size(b);
    if (!size || open == std::string_view::npos) return {};
    const Rgba ink = colour_of(inks.ink).value_or(Rgba{0, 0, 0, 255}), ground = colour_of(inks.ground).value_or(Rgba{});
    std::vector<std::uint8_t> bits;
    for (std::size_t i = open + 1; i < s.size() && s[i] != '}';) {
        if (s[i] < '0' || s[i] > '9') { ++i; continue; }
        const bool hex = s[i] == '0' && i + 1 < s.size() && (s[i + 1] == 'x' || s[i + 1] == 'X');
        const char* const from = s.data() + i + (hex ? 2 : 0);
        unsigned v = 0;
        const char* const end = std::from_chars(from, std::min(from + 8, s.data() + s.size()), v, hex ? 16 : s[i] == '0' ? 8 : 10).ptr;
        bits.push_back(static_cast<std::uint8_t>(v));
        i = std::max(i + 1, static_cast<std::size_t>(end - s.data()));
    }
    Picture p = blank(size->first, size->second);
    const auto w = static_cast<std::size_t>(p.w), stride = (w + 7) / 8;
    for (std::size_t n = 0; n < p.rgba.size() / 4; ++n) {
        const std::size_t at = n / w * stride + n % w / 8;
        put(p, n, at < bits.size() && (bits[at] >> (n % w % 8) & 1) != 0 ? ink : ground);
    }
    return p;
}

Size pnm_size(Bytes b) {
    const Pnm p = pnm_head(text(b));
    return p.kind == 0 ? std::nullopt : sized(p.w, p.h);
}

Picture pnm(Bytes in, const Inks& inks) {
    const std::string_view b = text(in);
    const Pnm p = pnm_head(b);
    if (p.kind == 0) return {};
    Picture d = blank(p.w, p.h);
    const std::size_t w = static_cast<std::size_t>(p.w), all = d.rgba.size() / 4;
    const Rgba ink = colour_of(inks.ink).value_or(Rgba{0, 0, 0, 255}), ground = colour_of(inks.ground).value_or(Rgba{255, 255, 255, 255});
    std::size_t i = p.at;
    if (p.kind == 1) {
        for (std::size_t n = 0; n < all && i < b.size(); ++i)
            if (b[i] == '0' || b[i] == '1') put(d, n++, b[i] == '1' ? ink : ground);
        return d;
    }
    if (p.kind == 4) {
        const std::size_t stride = (w + 7) / 8;
        for (std::size_t n = 0; n < all; ++n) put(d, n, (at8(in, i + n / w * stride + n % w / 8) >> (7 - n % w % 8) & 1) != 0 ? ink : ground);
        return d;
    }
    const bool plain = p.kind < 4, rgb = p.kind % 3 == 0;
    const auto sample = [&]() -> std::uint8_t {
        int v = 0;
        if (plain) v = pnm_number(b, i).value_or(0);
        else if (p.max > 255) { v = static_cast<int>(be16(in, i)); i += 2; }
        else { v = static_cast<int>(at8(in, i)); ++i; }
        return static_cast<std::uint8_t>(std::min(v, p.max) * 255 / p.max);
    };
    for (std::size_t n = 0; n < all && i < b.size(); ++n) {
        const std::uint8_t r = sample(), g = rgb ? sample() : r, bl = rgb ? sample() : r;
        put(d, n, {r, g, bl, 255});
    }
    return d;
}

} // namespace eemacs::pictures
