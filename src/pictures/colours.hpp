#pragma once
// eemacs::pictures — colours by their names.

#include "parts.hpp"

#include <array>

namespace eemacs::pictures {

struct Rgba { std::uint8_t r = 0, g = 0, b = 0, a = 0; };

/// "#rgb", "#rrggbb", "#rrrrggggbbbb", "None"; other names are the caller's to know.
[[nodiscard]] std::optional<Rgba> colour_of(std::string_view c);

} // namespace eemacs::pictures
