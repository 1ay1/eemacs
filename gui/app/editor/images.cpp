#include "editor/images.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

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

std::mutex                                                          g_m;
std::map<std::uint64_t, std::optional<std::pair<float, float>>>     g_sizes;   // natural sizes by spec key

} // namespace

ImageKind image_kind(const eemacs::core::ImageSpec& s) {
    if (s.type == "png") return ImageKind::png;
    if (s.type == "svg") return ImageKind::svg;
    const std::string head = bytes_of(s, 2048);
    if (head.size() >= 8 && static_cast<unsigned char>(head[0]) == 0x89 && head.substr(1, 3) == "PNG") return ImageKind::png;
    if (looks_svg(head)) return ImageKind::svg;
    const std::string_view f = s.file;
    if (f.ends_with(".png")) return ImageKind::png;
    if (f.ends_with(".svg")) return ImageKind::svg;
    return ImageKind::unknown;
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
        case ImageKind::unknown: break;
    }
    std::lock_guard lk(g_m);
    if (g_sizes.size() > 4096) g_sizes.clear();
    g_sizes[s.key] = r;
    return r;
}

mayag::ImageData decode_image(const eemacs::core::ImageSpec& s, int w, int h) {
    mayag::ImageData out;
    mayag::imageio::DecodedImage d;
    const std::string b = bytes_of(s);
    switch (image_kind(s)) {
        case ImageKind::png:
            d = mayag::imageio::decode_png({reinterpret_cast<const std::uint8_t*>(b.data()), b.size()});
            break;
        case ImageKind::svg:   // rasterised at the size it is shown: as crisp as text
            d = mayag::imageio::render_svg(b, w, h);
            break;
        case ImageKind::unknown: break;
    }
    if (!d.ok()) return out;
    out.width = d.width;
    out.height = d.height;
    out.rgba = std::move(d.rgba);
    return out;
}

} // namespace eemacs::app
