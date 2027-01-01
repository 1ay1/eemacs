// eemacs::pictures — which format it is, and at what size it is shown.

#include "parts.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace eemacs::pictures {

Format format(Bytes b) noexcept {
    const std::string_view s = text(b.first(std::min<std::size_t>(b.size(), 2048)));
    const auto is = [&](std::size_t at, std::string_view what) { return s.size() >= at + what.size() && s.substr(at, what.size()) == what; };
    using namespace std::string_view_literals;
    if (is(0, "\x89PNG"sv)) return Format::png;
    if (is(0, "\xFF\xD8"sv)) return Format::jpeg;
    if (is(0, "GIF8"sv)) return Format::gif;
    if (is(0, "RIFF"sv) && is(8, "WEBP"sv)) return Format::webp;
    if (is(0, "\xFF\x0A"sv) || is(0, "\0\0\0\x0CJXL \r\n\x87\n"sv)) return Format::jxl;
    if (is(0, "II*\0"sv) || is(0, "MM\0*"sv) || is(0, "II+\0"sv) || is(0, "MM\0+"sv)) return Format::tiff;
    if (is(4, "ftyp"sv)) {
        const std::size_t end = std::min<std::size_t>(be32(b, 0), s.size());
        bool heic = false;
        for (std::size_t i = 8; i + 4 <= end; i += 4) {   // what it is, then what else it can be read as
            if (is(i, "avif"sv) || is(i, "avis"sv)) return Format::avif;
            heic = heic || is(i, "hei"sv) || is(i, "hev"sv) || is(i, "mif1"sv) || is(i, "msf1"sv);
        }
        return heic ? Format::heic : Format::unknown;
    }
    if (is(0, "BM"sv) && s.size() >= 26 && (le32(b, 14) == 12 || (le32(b, 14) >= 40 && le32(b, 14) <= 1024))) return Format::bmp;
    if (is_ico(b)) return Format::ico;
    if (s.find("<svg") != s.npos) return Format::svg;
    if (s.find("/* XPM */") != s.npos) return Format::xpm;
    if (s.size() > 3 && s[0] == 'P' && s[1] >= '1' && s[1] <= '6' && (s[2] == ' ' || s[2] == '\n' || s[2] == '\r' || s[2] == '\t' || s[2] == '#')) return Format::pnm;
    if (s.find("#define") != s.npos && s.find("_width") != s.npos && s.find("_height") != s.npos) return Format::xbm;
    return Format::unknown;
}

std::string_view name(Format f) noexcept {
    switch (f) {
        case Format::png: return "PNG";
        case Format::jpeg: return "JPEG";
        case Format::gif: return "GIF";
        case Format::webp: return "WebP";
        case Format::avif: return "AVIF";
        case Format::heic: return "HEIC";
        case Format::jxl: return "JPEG XL";
        case Format::tiff: return "TIFF";
        case Format::bmp: return "BMP";
        case Format::ico: return "Icon";
        case Format::svg: return "SVG";
        case Format::xpm: return "XPM";
        case Format::xbm: return "XBM";
        case Format::pnm: return "PNM";
        case Format::unknown: break;
    }
    return "";
}

namespace {

[[nodiscard]] Size size_as_it_lies(Bytes b) {
    switch (format(b)) {
        case Format::png: return png_size(b);
        case Format::jpeg: return jpeg_size(b);
        case Format::gif: return gif_size(b);
        case Format::webp: return webp_size(b);
        case Format::avif: return avif_size(b);
        case Format::heic: return heif_size(b);
        case Format::jxl: return jxl_size(b);
        case Format::tiff: return tiff_size(b);
        case Format::bmp: return bmp_size(b);
        case Format::ico: return ico_size(b);
        case Format::svg: return svg_size(b);
        case Format::xpm: return xpm_size(b);
        case Format::xbm: return xbm_size(b);
        case Format::pnm: return pnm_size(b);
        case Format::unknown: break;
    }
    return std::nullopt;
}

[[nodiscard]] Picture as_it_lies(Bytes b, int w, int h, const Inks& inks, int way) {
    switch (format(b)) {
        case Format::png: return png(b);
        case Format::jpeg: {
            // ours is the faster one at its own size, the system's at a half and less
            const auto s = jpeg_size(b);
            const bool small = s && w > 0 && h > 0 && (s->first + 1) / 2 >= w && (s->second + 1) / 2 >= h;
            Picture p = small ? turbo_jpeg(b, w, h) : jpeg(b, w, h);
            if (!p.ok()) p = small ? jpeg(b, w, h) : turbo_jpeg(b, w, h);
            return p;
        }
        case Format::gif: return gif(b);
        case Format::webp: return webp(b);
        case Format::avif: return avif(b);
        case Format::heic: return heif(b);
        case Format::jxl: return jxl(b);
        case Format::tiff: return tiff(b, way);
        case Format::bmp: return bmp(b);
        case Format::ico: return ico(b);
        case Format::svg: return svg(b, w, h, inks);
        case Format::xpm: return xpm(b);
        case Format::xbm: return xbm(b, inks);
        case Format::pnm: return pnm(b, inks);
        case Format::unknown: break;
    }
    return {};
}

} // namespace

std::optional<std::pair<int, int>> size(Bytes b) {
    Size s = size_as_it_lies(b);
    if (s && way_up(b) >= 5) std::swap(s->first, s->second);
    return s;
}

Picture decode(Bytes b, int w, int h) { return decode(b, w, h, {}); }

Picture decode(Bytes b, int w, int h, const Inks& inks) {
    const int way = way_up(b);
    if (way >= 5) std::swap(w, h);
    return turned(as_it_lies(b, w, h, inks, way), way);
}

bool is_picture(std::string_view file) noexcept {
    const auto dot = file.rfind('.');
    if (dot == std::string_view::npos || file.size() - dot > 5) return false;
    std::array<char, 6> e{};
    std::ranges::transform(file.substr(dot + 1), e.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    constexpr std::array<std::string_view, 22> kAll{"png", "apng", "jpg", "jpeg", "jfif", "gif", "webp", "avif", "heic", "heif", "jxl", "tif", "tiff",
                                                    "bmp", "ico", "svg", "xbm", "xpm", "pbm", "pgm", "pnm", "ppm"};
    return std::ranges::contains(kAll, std::string_view(e.data()));
}

std::unique_ptr<Film> film(std::shared_ptr<const std::vector<std::uint8_t>> b) {
    if (!b) return nullptr;
    switch (format(*b)) {
        case Format::gif: return gif_film(std::move(b));
        case Format::png: return png_film(std::move(b));
        case Format::webp: return webp_film(std::move(b));
        default: return nullptr;
    }
}

namespace {

/// Which of `from` places make up each of `to`, and how much each counts.
struct Shares {
    struct Span { std::size_t at = 0, n = 0, first = 0; };
    std::vector<Span> spans{};
    std::vector<float> part{};

    Shares(int from, int to) {
        const double step = static_cast<double>(from) / to;
        for (int i = 0; i < to; ++i) {
            const bool small = step > 1;   // averaged; else between the two nearest
            const double mid = (i + 0.5) * step, a = small ? i * step : mid - 0.5, b = small ? a + step : mid + 0.5;
            const int lo = std::max(0, static_cast<int>(std::max(a, 0.0))), hi = std::min(from - 1, static_cast<int>(b));
            Span s{static_cast<std::size_t>(std::min(lo, hi)), 0, part.size()};
            double all = 0;
            for (int k = std::min(lo, hi); k <= hi; ++k, ++s.n) {
                const double n = std::max(1e-6, std::min(b, k + 1.0) - std::max(a, static_cast<double>(k)));
                part.push_back(static_cast<float>(n));
                all += n;
            }
            for (std::size_t k = s.first; k < part.size(); ++k) part[k] = static_cast<float>(static_cast<double>(part[k]) / all);
            spans.push_back(s);
        }
    }
};

} // namespace

Picture scaled(const Picture& p, int w, int h) {
    if (!p.ok() || !fits(w, h)) return {};
    if (w == p.w && h == p.h) return p;
    Picture out = blank(w, h);
    const Shares across(p.w, w), down(p.h, h);
    const auto from = static_cast<std::size_t>(p.w), n = static_cast<std::size_t>(w) * 4;
    std::vector<float> wide(from * 4), sum(n);
    std::uint8_t* to = out.rgba.data();
    for (const Shares::Span& rows : down.spans) {
        // the rows together first: what is left to do across is one row's work.
        // A colour counts as much as it can be seen
        std::ranges::fill(wide, 0.0f);
        for (std::size_t k = 0; k < rows.n; ++k) {
            const std::uint8_t* in = &p.rgba[(rows.at + k) * from * 4];
            const float s = down.part[rows.first + k], t = s / 255.0f;
            for (std::size_t x = 0; x < from; ++x) {
                const float a = static_cast<float>(in[x * 4 + 3]) * t;
                wide[x * 4] += static_cast<float>(in[x * 4]) * a;
                wide[x * 4 + 1] += static_cast<float>(in[x * 4 + 1]) * a;
                wide[x * 4 + 2] += static_cast<float>(in[x * 4 + 2]) * a;
                wide[x * 4 + 3] += static_cast<float>(in[x * 4 + 3]) * s;
            }
        }
        for (const Shares::Span& cols : across.spans) {
            std::array<float, 4> c{};
            const float* in = &wide[cols.at * 4];
            const float* part = &across.part[cols.first];
            for (std::size_t k = 0; k < cols.n; ++k, in += 4)
                for (std::size_t i = 0; i < 4; ++i) c[i] += in[i] * part[k];
            const float back = c[3] > 0 ? 255.0f / c[3] : 0.0f;
            for (std::size_t i = 0; i < 3; ++i) *to++ = static_cast<std::uint8_t>(std::min(c[i] * back + 0.5f, 255.0f));
            *to++ = static_cast<std::uint8_t>(std::min(c[3] + 0.5f, 255.0f));
        }
    }
    return out;
}

} // namespace eemacs::pictures
