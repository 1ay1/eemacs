#pragma once
// eemacs::app — Lisp's images, drawn by mayag (insert-image, put-image,
// svg.el, an image-mode buffer): no librsvg, no cairo, no gdk-pixbuf.
//
//   measure   a picture's natural size, from its header: cheap, cached by
//             spec key, and safe from any thread — the engine's `image-size'
//             asks it
//   decode    the pixels at the size they're shown, on a worker (by
//             eemacs::pictures); uploaded as a texture
//
// A window's DisplayMap learns each image's texture and size (with_images),
// so the text area draws it in place and lines with tall images grow.

#include <cstdint>
#include <optional>
#include <utility>

#include <mayag/render/draw_list.hpp>

#include <eemacs/core/display.hpp>
#include <eemacs/pictures/pictures.hpp>

namespace eemacs::app {

/// A picture's file larger than this is not read.
inline constexpr std::uintmax_t kLargestPicture = std::uintmax_t{512} << 20;

/// `file` on this computer: itself, or a copy of one on a server. nullopt
/// while the copy is on its way (a snapshot follows it); "" when there is none.
[[nodiscard]] std::optional<std::string> picture_here(const std::string& file);

/// What a spec's bytes hold.
[[nodiscard]] pictures::Format picture_format(const eemacs::core::ImageSpec& s);

/// The natural size in pixels, or nullopt if it can't be shown. Cached;
/// thread safe.
[[nodiscard]] std::optional<std::pair<float, float>> measure_image(const eemacs::core::ImageSpec& s);

/// Decode at `w` x `h` pixels (worker thread). Invalid ImageData on failure.
[[nodiscard]] mayag::ImageData decode_image(const eemacs::core::ImageSpec& s, int w, int h);

} // namespace eemacs::app
