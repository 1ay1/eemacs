#pragma once
// eemacs::pictures — what its own files share: a decoder for each format.

#include <eemacs/pictures/pictures.hpp>

#include <cstddef>
#include <string_view>

namespace eemacs::pictures {

constexpr long long kMostPixels = 100'000'000;   // more than this is a trap, not a photograph

using Size = std::optional<std::pair<int, int>>;

[[nodiscard]] constexpr bool fits(long long w, long long h) noexcept {
    return w > 0 && h > 0 && w <= kMostPixels && h <= kMostPixels && w * h <= kMostPixels;
}
/// A film draws and copies all of it for every frame, so it has to be smaller.
[[nodiscard]] constexpr bool may_move(long long w, long long h) noexcept { return fits(w, h) && w * h <= 25'000'000; }
[[nodiscard]] inline Size sized(long long w, long long h) {
    if (!fits(w, h)) return std::nullopt;
    return std::pair{static_cast<int>(w), static_cast<int>(h)};
}
/// A picture of that size, see-through; not ok() when it is too large.
[[nodiscard]] inline Picture blank(long long w, long long h) {
    Picture p;
    if (!fits(w, h)) return p;
    p.w = static_cast<int>(w);
    p.h = static_cast<int>(h);
    p.rgba.resize(static_cast<std::size_t>(w * h) * 4);
    return p;
}
[[nodiscard]] inline std::string_view text(Bytes b) { return {reinterpret_cast<const char*>(b.data()), b.size()}; }

// numbers in a file; 0 past its end
[[nodiscard]] inline std::uint32_t at8(Bytes b, std::size_t i) { return i < b.size() ? b[i] : 0u; }
[[nodiscard]] inline std::uint32_t le16(Bytes b, std::size_t i) { return at8(b, i) | at8(b, i + 1) << 8; }
[[nodiscard]] inline std::uint32_t le32(Bytes b, std::size_t i) { return le16(b, i) | le16(b, i + 2) << 16; }
[[nodiscard]] inline std::uint32_t be16(Bytes b, std::size_t i) { return at8(b, i) << 8 | at8(b, i + 1); }
[[nodiscard]] inline std::uint32_t be32(Bytes b, std::size_t i) { return be16(b, i) << 16 | be16(b, i + 2); }

/// Calls `f(name, body)` for each box of a HEIC, an AVIF or a JPEG XL.
template <class F> void boxes(Bytes b, F&& f) {
    for (std::size_t p = 0; p + 8 <= b.size();) {
        std::uint64_t n = be32(b, p);
        const std::size_t head = n == 1 ? 16 : 8;
        if (n == 1) n = static_cast<std::uint64_t>(be32(b, p + 8)) << 32 | be32(b, p + 12);
        if (n == 0 || n > b.size() - p) n = b.size() - p;
        if (n < head) return;
        f(text(b.subspan(p + 4, 4)), b.subspan(p + head, static_cast<std::size_t>(n) - head));
        p += static_cast<std::size_t>(n);
    }
}

using Data = std::shared_ptr<const std::vector<std::uint8_t>>;

[[nodiscard]] std::vector<std::uint8_t> colour_profile(Bytes b);
[[nodiscard]] std::string profile_name(Bytes icc);

[[nodiscard]] Size jpeg_size(Bytes b);
[[nodiscard]] Picture jpeg(Bytes b, int w, int h);

[[nodiscard]] Size gif_size(Bytes b);
[[nodiscard]] Picture gif(Bytes b);
[[nodiscard]] std::unique_ptr<Film> gif_film(Data b);

[[nodiscard]] Size svg_size(Bytes b);
[[nodiscard]] Picture svg(Bytes b, int w, int h, const Inks& inks);

[[nodiscard]] Size png_size(Bytes b);
[[nodiscard]] Picture png(Bytes b);
[[nodiscard]] bool png_bomb(Bytes b);   // it unpacks to more than its header says
[[nodiscard]] std::unique_ptr<Film> png_film(Data b);

[[nodiscard]] Size bmp_size(Bytes b);
[[nodiscard]] Picture bmp(Bytes b);
[[nodiscard]] bool is_ico(Bytes b);
[[nodiscard]] Size ico_size(Bytes b);
[[nodiscard]] Picture ico(Bytes b);

[[nodiscard]] Size xpm_size(Bytes b);
[[nodiscard]] Picture xpm(Bytes b);
[[nodiscard]] Size xbm_size(Bytes b);
[[nodiscard]] Picture xbm(Bytes b, const Inks& inks);
[[nodiscard]] Size pnm_size(Bytes b);
[[nodiscard]] Picture pnm(Bytes b, const Inks& inks);

// by the system's libraries (system.cpp); nothing where there is none
[[nodiscard]] std::vector<std::uint8_t> squeezed(Bytes b);   // a zlib stream
[[nodiscard]] Picture turbo_jpeg(Bytes b, int w, int h);
[[nodiscard]] Size webp_size(Bytes b);
[[nodiscard]] Picture webp(Bytes b);
[[nodiscard]] std::unique_ptr<Film> webp_film(Data b);
[[nodiscard]] Size avif_size(Bytes b);
[[nodiscard]] Size heif_size(Bytes b);
[[nodiscard]] Picture heif(Bytes b);
[[nodiscard]] Picture avif(Bytes b);
[[nodiscard]] Size jxl_size(Bytes b);
[[nodiscard]] Picture jxl(Bytes b);
[[nodiscard]] Size tiff_size(Bytes b);
[[nodiscard]] Picture tiff(Bytes b, int way);   // as it lies there

} // namespace eemacs::pictures
