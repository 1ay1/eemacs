#pragma once
// eemacs::pictures — picture files as pixels, for both frontends: PNG, JPEG,
// GIF, BMP, ICO, SVG, XPM, XBM and PNM by eemacs's own code; WebP, AVIF, HEIC,
// JPEG XL and TIFF by the system's libraries where it has them (looked for
// when one is first asked for, never linked). Pure: any thread.

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace eemacs::pictures {

using Bytes = std::span<const std::uint8_t>;

/// RGBA, straight alpha, top down.
struct Picture {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    [[nodiscard]] bool ok() const noexcept { return w > 0 && h > 0 && rgba.size() == static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4; }
};

enum class Format : std::uint8_t { unknown, png, jpeg, gif, webp, avif, heic, jxl, tiff, bmp, ico, svg, xpm, xbm, pnm };

/// What `b` holds, by its first bytes (2 KB is enough).
[[nodiscard]] Format format(Bytes b) noexcept;
/// "PNG", "JPEG", "AVIF"...
[[nodiscard]] std::string_view name(Format f) noexcept;

/// Its width and height from its header alone; nullopt when it can't be shown.
/// 1 MB from the start is enough for most (a camera's notes come first);
/// when `says_later`, only the whole file tells. A photograph is upright here
/// and everywhere below, however the camera was held.
[[nodiscard]] std::optional<std::pair<int, int>> size(Bytes b);
[[nodiscard]] bool says_later(Bytes b);

/// The picture, its first when it has several; not ok() when it can't be
/// shown (one cut short shows what there is). `w` and `h` say how large it
/// will be shown, 0 for its own size: a drawing comes out exactly that large,
/// a photograph no smaller than that, and maybe no larger than it needs to be.
[[nodiscard]] Picture decode(Bytes b, int w = 0, int h = 0);

/// The colours ("#rrggbb", a common name, "") of a picture that has none of
/// its own: a bitmap's set and clear bits, a drawing that names no colour.
struct Inks { std::string_view ink{}, ground{}; };
[[nodiscard]] Picture decode(Bytes b, int w, int h, const Inks& inks);

/// `p` at `w` by `h`: averaged when smaller, so that no detail shimmers.
[[nodiscard]] Picture scaled(const Picture& p, int w, int h);

/// Which way up a picture lies in its file, as cameras count: 1 upright, 2
/// mirrored, 3 on its head, 4 mirrored on its head, 6 to be turned right, 8 to
/// be turned left, 5 and 7 those mirrored. `size` and `decode` have seen to it.
[[nodiscard]] int way_up(Bytes b);
/// The way of what lies `way` and is then turned by `more`.
[[nodiscard]] int turned_on(int way, int more);
/// `p`, which lies that way, upright.
[[nodiscard]] Picture turned(Picture p, int way);
/// The same JPEG saying it lies `way`: not a pixel is lost. Empty when it can't.
[[nodiscard]] std::vector<std::uint8_t> jpeg_turned(Bytes b, int way);

/// `p` as a PNG's file. Empty when it isn't ok().
[[nodiscard]] std::vector<std::uint8_t> png_of(const Picture& p);

/// Is this the name of a picture's file (eemacs-picture-files)?
[[nodiscard]] bool is_picture(std::string_view file) noexcept;

/// What the file says of itself: when it was taken, with what, where...
struct Detail { std::string_view what; std::string is; };
[[nodiscard]] std::vector<Detail> details(Bytes b);

/// A picture that moves (GIF, animated WebP, APNG), a frame at a time: only
/// the frame that is asked for is ever held.
class Film {
  public:
    virtual ~Film() = default;
    [[nodiscard]] virtual int w() const noexcept = 0;
    [[nodiscard]] virtual int h() const noexcept = 0;
    /// The next frame, whole, and for how many milliseconds it is shown (20 at
    /// the least). After the last comes the first again, as often as the file
    /// says; nullopt when it has come to its end and rests on the last.
    struct Frame { std::shared_ptr<const Picture> picture; int ms = 100; };
    [[nodiscard]] virtual std::optional<Frame> next() = 0;
};
/// Null when `b` holds only one picture. Keeps `b`.
[[nodiscard]] std::unique_ptr<Film> film(std::shared_ptr<const std::vector<std::uint8_t>> b);

} // namespace eemacs::pictures
