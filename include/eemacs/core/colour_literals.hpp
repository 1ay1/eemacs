#pragma once
// eemacs::core — the colours written in a line of code.
//
// "#f0883c", "#fff", rgb(240 136 60 / 50%), hsl(27, 86%, 59%): where each is
// and what colour it is, for the window to show it under the text.

#include <cstdint>
#include <string_view>
#include <vector>

namespace eemacs::core {

struct ColourLiteral {
    int          beg = 0, end = 0;   // columns [beg, end)
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
    friend bool operator==(const ColourLiteral&, const ColourLiteral&) = default;
};

/// Files whose short "#abc" is a colour wherever it stands (styles, markup).
/// Elsewhere it may be an issue's number or a word, and only counts in quotes
/// of its own.
[[nodiscard]] bool colours_file(std::string_view file) noexcept;

/// The colours in `line`, left to right.
[[nodiscard]] std::vector<ColourLiteral> colour_literals(std::string_view line, bool styles);

} // namespace eemacs::core
