#include "editor/images.hpp"

#include <eemacs/gui/widgets/frame/window_tree/window/web_view/web_view.hpp>

#include "editor/gradient.hpp"
#include "editor/photo.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <thread>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include <eemacs/core/remote.hpp>

#include "editor/backend.hpp"

#include <mayag/image/png_decode.hpp>
#include <mayag/image/svg.hpp>

namespace eemacs::app {

namespace {

[[nodiscard]] std::string read_file(const std::string& path, std::size_t limit = 0) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    if (limit) {
        std::string s(limit, '\0');
        f.read(s.data(), static_cast<std::streamsize>(limit));
        s.resize(static_cast<std::size_t>(f.gcount()));
        return s;
    }
    return {std::istreambuf_iterator<char>(f), {}};
}

/// The bytes of the picture: :data, else the file.
[[nodiscard]] std::string bytes_of(const eemacs::core::ImageSpec& s, std::size_t limit = 0) {
    if (s.data) return limit ? s.data->substr(0, limit) : *s.data;
    return s.file.empty() ? std::string() : read_file(s.file, limit);
}

[[nodiscard]] bool looks_svg(std::string_view b) {
    const auto head = b.substr(0, 2048);
    return head.find("<svg") != std::string_view::npos;
}

// ── the formats Emacs's own Lisp draws with ─────────────────────────────

struct Rgba { std::uint8_t r = 0, g = 0, b = 0, a = 0; };

/// "#rgb", "#rrggbb", "#rrrrggggbbbb", "None"; other names are the caller's to know.
[[nodiscard]] std::optional<Rgba> colour_of(std::string_view c) {
    const auto hex = [](char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; };
    if (c.starts_with('#') && (c.size() - 1) % 3 == 0 && c.size() > 3) {
        const std::size_t n = (c.size() - 1) / 3;
        std::uint8_t v[3];
        for (std::size_t k = 0; k < 3; ++k) {
            const int hi = hex(c[1 + k * n]), lo = n > 1 ? hex(c[2 + k * n]) : hi;
            if (hi < 0 || lo < 0) return std::nullopt;
            v[k] = static_cast<std::uint8_t>(hi * 16 + lo);
        }
        return Rgba{v[0], v[1], v[2], 255};
    }
    std::string low;
    for (const char ch : c) if (ch != ' ') low += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
    static const std::map<std::string, Rgba, std::less<>> names{
        {"none", {}}, {"black", {0, 0, 0, 255}}, {"white", {255, 255, 255, 255}}, {"red", {255, 0, 0, 255}}, {"green", {0, 255, 0, 255}},
        {"blue", {0, 0, 255, 255}}, {"yellow", {255, 255, 0, 255}}, {"cyan", {0, 255, 255, 255}}, {"magenta", {255, 0, 255, 255}},
        {"gray", {190, 190, 190, 255}}, {"grey", {190, 190, 190, 255}}, {"orange", {255, 165, 0, 255}}, {"brown", {165, 42, 42, 255}},
        {"darkgreen", {0, 100, 0, 255}}, {"darkblue", {0, 0, 139, 255}}, {"navy", {0, 0, 128, 255}}, {"gold", {255, 215, 0, 255}},
        {"lightgray", {211, 211, 211, 255}}, {"lightgrey", {211, 211, 211, 255}}, {"darkgray", {169, 169, 169, 255}}};
    if (const auto it = names.find(low); it != names.end()) return it->second;
    if ((low.starts_with("gray") || low.starts_with("grey")) && low.size() > 4) {   // gray0 .. gray100
        int n = 0;
        for (const char ch : low.substr(4)) if (ch >= '0' && ch <= '9') n = n * 10 + (ch - '0'); else return std::nullopt;
        const auto v = static_cast<std::uint8_t>(std::min(n, 100) * 255 / 100);
        return Rgba{v, v, v, 255};
    }
    return std::nullopt;
}

constexpr int kMaxSide = 8192;

/// The strings of an XPM, in order: its size, its colours, its rows.
[[nodiscard]] std::vector<std::string_view> xpm_strings(std::string_view b, std::size_t most) {
    std::vector<std::string_view> out;
    for (std::size_t i = 0; i < b.size() && out.size() < most;) {
        if (b.substr(i, 2) == "/*") { const auto e = b.find("*/", i + 2); if (e == std::string_view::npos) break; i = e + 2; continue; }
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

[[nodiscard]] mayag::imageio::DecodedImage decode_xpm(std::string_view b) {
    mayag::imageio::DecodedImage d;
    const auto head = xpm_strings(b, 1);
    if (head.empty()) return d;
    const auto n = numbers(head[0], 4);
    if (n.size() < 4 || n[0] < 1 || n[1] < 1 || n[0] > kMaxSide || n[1] > kMaxSide || n[2] < 1 || n[2] > 65536 || n[3] < 1 || n[3] > 8) return d;
    const auto w = static_cast<std::size_t>(n[0]), h = static_cast<std::size_t>(n[1]), colours = static_cast<std::size_t>(n[2]),
               cpp = static_cast<std::size_t>(n[3]);
    const auto all = xpm_strings(b, 1 + colours + h);
    if (all.size() < 1 + colours + h) return d;
    std::map<std::string_view, Rgba> table;
    for (std::size_t i = 0; i < colours; ++i) {
        const std::string_view l = all[1 + i];
        if (l.size() < cpp) return d;
        // KEY COLOUR pairs: "c" in colour, "C" what :color-symbols said (it wins), "g", "m"
        std::string best;
        int rank = 0;
        std::vector<std::string_view> w_;
        for (std::size_t k = cpp; k < l.size();) {
            while (k < l.size() && (l[k] == ' ' || l[k] == '\t')) ++k;
            std::size_t e = k;
            while (e < l.size() && l[e] != ' ' && l[e] != '\t') ++e;
            if (e > k) w_.push_back(l.substr(k, e - k));
            k = e;
        }
        const auto rank_of = [](std::string_view s) { return s == "C" ? 5 : s == "c" ? 4 : s == "g" ? 3 : s == "g4" ? 2 : s == "m" ? 1 : s == "s" ? 0 : -1; };
        for (std::size_t k = 0; k < w_.size();) {
            const int r = rank_of(w_[k]);
            std::string val;
            for (++k; k < w_.size() && (val.empty() || rank_of(w_[k]) < 0); ++k) val += (val.empty() ? "" : " ") + std::string(w_[k]);
            if (r > rank) best = val, rank = r;
        }
        table[l.substr(0, cpp)] = colour_of(best).value_or(Rgba{128, 128, 128, 255});
    }
    d.width = static_cast<int>(w), d.height = static_cast<int>(h);
    d.rgba.assign(w * h * 4, 0);
    for (std::size_t y = 0; y < h; ++y) {
        const std::string_view row = all[1 + colours + y];
        for (std::size_t x = 0; x < w && (x + 1) * cpp <= row.size(); ++x)
            if (const auto it = table.find(row.substr(x * cpp, cpp)); it != table.end()) {
                const std::size_t o = (y * w + x) * 4;
                d.rgba[o] = it->second.r, d.rgba[o + 1] = it->second.g, d.rgba[o + 2] = it->second.b, d.rgba[o + 3] = it->second.a;
            }
    }
    return d;
}

/// "#define NAME_width 16" ... of an XBM.
[[nodiscard]] std::pair<int, int> xbm_size(std::string_view b) {
    const auto of = [&](std::string_view what) {
        const auto at = b.find(what);
        if (at == std::string_view::npos) return 0;
        const auto n = numbers(b.substr(at + what.size(), 24), 1);
        return n.empty() ? 0 : n[0];
    };
    const int w = of("_width"), h = of("_height");
    return w > 0 && h > 0 && w <= kMaxSide && h <= kMaxSide ? std::pair{w, h} : std::pair{0, 0};
}

[[nodiscard]] mayag::imageio::DecodedImage decode_xbm(std::string_view b, const eemacs::core::ImageSpec& s) {
    mayag::imageio::DecodedImage d;
    const auto [w, h] = xbm_size(b);
    const auto open = b.find('{');
    if (w == 0 || open == std::string_view::npos) return d;
    const Rgba ink = colour_of(s.ink).value_or(Rgba{0, 0, 0, 255}), ground = colour_of(s.ground).value_or(Rgba{});
    std::vector<int> bytes;
    for (std::size_t i = open + 1; i < b.size() && b[i] != '}';) {
        if (b[i] >= '0' && b[i] <= '9') {
            char* end = nullptr;
            const std::string num(b.substr(i, 12));
            bytes.push_back(static_cast<int>(std::strtol(num.c_str(), &end, 0)) & 0xFF);
            i += static_cast<std::size_t>(std::max<std::ptrdiff_t>(1, end - num.c_str()));
        } else ++i;
    }
    const std::size_t stride = (static_cast<std::size_t>(w) + 7) / 8;
    d.width = w, d.height = h;
    d.rgba.reserve(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (std::size_t y = 0; y < static_cast<std::size_t>(h); ++y)
        for (std::size_t x = 0; x < static_cast<std::size_t>(w); ++x) {
            const std::size_t at = y * stride + x / 8;
            const Rgba& c = at < bytes.size() && (bytes[at] >> (x % 8) & 1) ? ink : ground;
            d.rgba.insert(d.rgba.end(), {c.r, c.g, c.b, c.a});
        }
    return d;
}

/// PBM, PGM and PPM: P1..P6.
struct Pnm { int kind = 0, w = 0, h = 0, max = 1; std::size_t at = 0; };
[[nodiscard]] std::optional<int> pnm_number(std::string_view b, std::size_t& i) {
    for (;;) {
        while (i < b.size() && (b[i] == ' ' || b[i] == '\n' || b[i] == '\r' || b[i] == '\t')) ++i;
        if (i < b.size() && b[i] == '#') { while (i < b.size() && b[i] != '\n') ++i; continue; }
        break;
    }
    if (i >= b.size() || b[i] < '0' || b[i] > '9') return std::nullopt;
    int n = 0;
    while (i < b.size() && b[i] >= '0' && b[i] <= '9' && n < 1000000) n = n * 10 + (b[i++] - '0');
    return n;
}
[[nodiscard]] Pnm pnm_head(std::string_view b) {
    Pnm p;
    if (b.size() < 3 || b[0] != 'P' || b[1] < '1' || b[1] > '6') return p;
    std::size_t i = 2;
    const auto w = pnm_number(b, i), h = pnm_number(b, i);
    if (!w || !h || *w < 1 || *h < 1 || *w > kMaxSide || *h > kMaxSide) return p;
    p.kind = b[1] - '0';
    if (p.kind != 1 && p.kind != 4) {
        const auto m = pnm_number(b, i);
        if (!m || *m < 1 || *m > 65535) return Pnm{};
        p.max = *m;
    }
    p.w = *w, p.h = *h, p.at = i + 1;   // one white space, then the pixels
    return p;
}
[[nodiscard]] mayag::imageio::DecodedImage decode_pnm(std::string_view b, const eemacs::core::ImageSpec& s) {
    mayag::imageio::DecodedImage d;
    const Pnm p = pnm_head(b);
    if (!p.kind) return d;
    const auto w = static_cast<std::size_t>(p.w), h = static_cast<std::size_t>(p.h);
    d.width = p.w, d.height = p.h;
    d.rgba.assign(w * h * 4, 255);
    const Rgba ink = colour_of(s.ink).value_or(Rgba{0, 0, 0, 255}), ground = colour_of(s.ground).value_or(Rgba{255, 255, 255, 255});
    std::size_t i = p.at;
    const auto put = [&](std::size_t n, Rgba c) { d.rgba[n * 4] = c.r, d.rgba[n * 4 + 1] = c.g, d.rgba[n * 4 + 2] = c.b, d.rgba[n * 4 + 3] = c.a; };
    if (p.kind == 1) {
        for (std::size_t n = 0; n < w * h && i < b.size(); ++i)
            if (b[i] == '0' || b[i] == '1') put(n++, b[i] == '1' ? ink : ground);
        return d;
    }
    if (p.kind == 4) {
        const std::size_t stride = (w + 7) / 8;
        for (std::size_t n = 0; n < w * h; ++n) {
            const std::size_t at = i + n / w * stride + n % w / 8;
            put(n, at < b.size() && (static_cast<unsigned char>(b[at]) >> (7 - n % w % 8) & 1) ? ink : ground);
        }
        return d;
    }
    const bool plain = p.kind < 4, rgb = p.kind % 3 == 0;
    const auto sample = [&]() -> std::uint8_t {
        int v = 0;
        if (plain) v = pnm_number(b, i).value_or(0);
        else if (p.max > 255) { v = i + 1 < b.size() ? static_cast<unsigned char>(b[i]) << 8 | static_cast<unsigned char>(b[i + 1]) : 0; i += 2; }
        else { v = i < b.size() ? static_cast<unsigned char>(b[i]) : 0; ++i; }
        return static_cast<std::uint8_t>(std::min(v, p.max) * 255 / p.max);
    };
    for (std::size_t n = 0; n < w * h; ++n) {
        const std::uint8_t r = sample();
        const std::uint8_t g = rgb ? sample() : r, bl = rgb ? sample() : r;
        put(n, {r, g, bl, 255});
    }
    return d;
}

/// An SVG that names no colour is drawn in the text's (Emacs's icons are:
/// black, they would be lost on a dark theme).
[[nodiscard]] std::string inked_svg(std::string b, const eemacs::core::ImageSpec& s) {
    const auto at = b.find("<svg");
    if (s.ink.empty() || at == std::string::npos) return b;
    const auto end = b.find('>', at);
    if (end == std::string::npos) return b;
    const std::string_view root = std::string_view(b).substr(at, end - at);
    std::string add;
    if (root.find(" color=") == std::string_view::npos) add += " color=\"" + s.ink + "\"";
    if (root.find("fill") == std::string_view::npos) add += " fill=\"" + s.ink + "\"";
    return b.insert(at + 4, add);
}

std::mutex                                                          g_m;
std::map<std::uint64_t, std::optional<std::pair<float, float>>>     g_sizes;   // natural sizes by spec key

} // namespace

ImageKind image_kind(const eemacs::core::ImageSpec& s) {
    if (s.type == "gradient") return ImageKind::gradient;
    if (s.type == "png") return ImageKind::png;
    if (s.type == "svg") return ImageKind::svg;
    if (s.type == "xpm") return ImageKind::xpm;
    if (s.type == "xbm") return ImageKind::xbm;
    if (s.type == "pbm") return ImageKind::pnm;
    const std::string head = bytes_of(s, 2048);
    if (head.size() >= 8 && static_cast<unsigned char>(head[0]) == 0x89 && head.substr(1, 3) == "PNG") return ImageKind::png;
    if (looks_svg(head)) return ImageKind::svg;
    if (head.find("/* XPM */") != std::string::npos) return ImageKind::xpm;
    if (head.starts_with("P") && pnm_head(head).kind) return ImageKind::pnm;
    if (head.find("_width") != std::string::npos && xbm_size(head).first) return ImageKind::xbm;
    const std::string_view f = s.file;
    if (f.ends_with(".png")) return ImageKind::png;
    if (f.ends_with(".svg")) return ImageKind::svg;
    return ImageKind::unknown;
}

std::optional<std::string> picture_here(const std::string& file) {
    namespace remote = eemacs::core::remote;
    const auto at = remote::place(file);
    if (!at) return file;
    struct Copy { std::string path; std::int64_t written = 0; bool coming = true; };
    static std::mutex mu;
    static auto& copies = *new std::map<std::string, Copy>();   // (a worker may outlive main)
    std::lock_guard lk(mu);
    if (const auto it = copies.find(file); it != copies.end()) {
        if (it->second.coming) return std::nullopt;
        // (known already, or it would not be asked: a look, not a wait)
        const auto now = remote::stat(at->host, at->path, [] { return true; }).modified;
        if (now == 0 || now == it->second.written) return it->second.path;
    }
    copies[file] = {};
    std::thread([file, at = *at] {
        const std::int64_t written = remote::stat(at.host, at.path).modified;
        std::error_code ec;
        const char* run = std::getenv("XDG_RUNTIME_DIR");
        const auto dir = (run && *run ? std::filesystem::path(run) : std::filesystem::temp_directory_path(ec)) / ("eemacs-pictures-" + std::to_string(::getpid()));
        std::filesystem::create_directories(dir, ec);
        const std::string to = (dir / (std::to_string(std::hash<std::string>{}(file) ^ static_cast<std::size_t>(written)) + std::filesystem::path(at.path).extension().string())).string();
        const bool ok = remote::get(at.host, at.path, to).ok;
        {
            std::lock_guard hold(mu);
            copies[file] = {ok ? to : std::string(), written, false};
        }
        if (g_engine) g_engine->post("(setq eemacs--picture-came t)");
    }).detach();
    return std::nullopt;
}

std::optional<std::pair<float, float>> measure_image(const eemacs::core::ImageSpec& s) {
    {
        std::lock_guard lk(g_m);
        if (const auto it = g_sizes.find(s.key); it != g_sizes.end()) return it->second;
    }
    std::optional<std::pair<float, float>> r;
    switch (image_kind(s)) {
        case ImageKind::png: {
            const std::string h = bytes_of(s, 24);   // signature + IHDR's width, height
            if (h.size() >= 24 && h.substr(12, 4) == "IHDR") {
                const auto be = [&](std::size_t o) {
                    return static_cast<std::uint32_t>(static_cast<unsigned char>(h[o])) << 24 |
                           static_cast<std::uint32_t>(static_cast<unsigned char>(h[o + 1])) << 16 |
                           static_cast<std::uint32_t>(static_cast<unsigned char>(h[o + 2])) << 8 |
                           static_cast<std::uint32_t>(static_cast<unsigned char>(h[o + 3]));
                };
                if (be(16) && be(20)) r = std::pair{static_cast<float>(be(16)), static_cast<float>(be(20))};
            }
            break;
        }
        case ImageKind::svg:
            if (const auto v = mayag::imageio::svg_size(bytes_of(s))) r = std::pair{v->x, v->y};
            break;
        case ImageKind::xpm: {
            const std::string b = bytes_of(s);
            if (const auto h = xpm_strings(b, 1); !h.empty())
                if (const auto n = numbers(h[0], 2); n.size() == 2 && n[0] > 0 && n[1] > 0) r = std::pair{static_cast<float>(n[0]), static_cast<float>(n[1])};
            break;
        }
        case ImageKind::xbm: {
            // a bitmap given as numbers has its size in the spec; its header otherwise
            const auto [w, h] = xbm_size(bytes_of(s));
            if (w) r = std::pair{static_cast<float>(w), static_cast<float>(h)};
            break;
        }
        case ImageKind::pnm:
            if (const auto p = pnm_head(bytes_of(s, 4096)); p.kind) r = std::pair{static_cast<float>(p.w), static_cast<float>(p.h)};
            break;
        case ImageKind::unknown: {
            const std::string b = bytes_of(s, 1 << 20);   // (a camera's notes come first)
            if (const auto p = photo_size({reinterpret_cast<const std::uint8_t*>(b.data()), b.size()}))
                r = std::pair{static_cast<float>(p->first), static_cast<float>(p->second)};
            break;
        }
        case ImageKind::gradient: break;
    }
    std::lock_guard lk(g_m);
    if (g_sizes.size() > 4096) g_sizes.clear();
    g_sizes[s.key] = r;
    return r;
}

namespace {
[[nodiscard]] mayag::ImageData decode_any(const eemacs::core::ImageSpec& s, int w, int h) {
    mayag::ImageData out;
    mayag::imageio::DecodedImage d;
    const std::string b = bytes_of(s);
    if (s.type == "rgba") {   // a page's canvas: "W H\n" and its pixels (web_canvas.cpp)
        const auto nl = b.find('\n'), sp = b.find(' ');
        if (nl == std::string::npos || sp > nl) return out;
        const int pw = std::atoi(b.c_str()), ph = std::atoi(b.c_str() + sp);
        if (pw <= 0 || ph <= 0 || b.size() - nl - 1 != static_cast<std::size_t>(pw) * static_cast<std::size_t>(ph) * 4) return out;
        out.width = pw;
        out.height = ph;
        out.rgba.assign(b.begin() + static_cast<std::ptrdiff_t>(nl) + 1, b.end());
        return out;
    }
    switch (image_kind(s)) {
        case ImageKind::png:
            d = mayag::imageio::decode_png({reinterpret_cast<const std::uint8_t*>(b.data()), b.size()});
            break;
        case ImageKind::svg:   // rasterised at the size it is shown: as crisp as text
            d = mayag::imageio::render_svg(inked_svg(b, s), w, h);
            break;
        case ImageKind::xpm: d = decode_xpm(b); break;
        case ImageKind::xbm: d = decode_xbm(b, s); break;
        case ImageKind::pnm: d = decode_pnm(b, s); break;
        case ImageKind::gradient: return decode_gradient(b, w, h);
        case ImageKind::unknown:
            return decode_photo({reinterpret_cast<const std::uint8_t*>(b.data()), b.size()});
    }
    if (!d.ok()) return out;
    out.width = d.width;
    out.height = d.height;
    out.rgba = std::move(d.rgba);
    return out;
}
} // namespace

mayag::ImageData decode_image(const eemacs::core::ImageSpec& s, int w, int h) {
    mayag::ImageData out = decode_any(s, w, h);
    if (s.mask)
        for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) out.rgba[i] = out.rgba[i + 1] = out.rgba[i + 2] = 255;
    if (s.under >= 0 && !s.mask) {
        std::array<std::uint8_t, 32 * 256> seen{};   // for each of 32 greys, each alpha
        for (std::size_t i = 0; i < seen.size(); ++i)
            seen[i] = static_cast<std::uint8_t>(std::lround(eemacs::gui::seen_alpha(static_cast<float>(i & 255) / 255, static_cast<float>(i >> 8) / 31, s.under) * 255));
        for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
            const std::uint8_t a = out.rgba[i + 3];
            if (a == 0 || a == 255) continue;
            const std::size_t grey = (54u * out.rgba[i] + 183u * out.rgba[i + 1] + 19u * out.rgba[i + 2]) >> 11;
            out.rgba[i + 3] = seen[grey << 8 | a];
        }
    }
    return out;
}

} // namespace eemacs::app
