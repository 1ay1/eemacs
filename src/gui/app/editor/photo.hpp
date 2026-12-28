#pragma once
// eemacs::app — photographs: JPEG (baseline and progressive) and GIF (its
// first picture), and WebP where the system has libwebp: mayag has no decoder
// for them. Pixels come out as RGBA,
// top down. Pure: any thread.

#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include <mayag/render/draw_list.hpp>

namespace eemacs::app {

/// The picture in `bytes`; not valid() when it is neither, or broken before
/// anything could be shown (a file cut short shows what there is).
[[nodiscard]] mayag::ImageData decode_photo(std::span<const std::uint8_t> bytes);

/// Its width and height, from its first bytes alone.
[[nodiscard]] std::optional<std::pair<int, int>> photo_size(std::span<const std::uint8_t> bytes) noexcept;

} // namespace eemacs::app
