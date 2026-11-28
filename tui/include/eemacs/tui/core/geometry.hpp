#pragma once
// eemacs::tui — geometry & identity vocabulary shared by every widget.
//
// Identities are distinct ENUM types, not ints: a WindowId cannot be passed
// where a PaneId is expected, and neither converts to an index by accident.

#include <algorithm>
#include <compare>
#include <cstdint>
#include <limits>

namespace eemacs::tui {

enum class WindowId : std::uint16_t {};
enum class SplitId  : std::uint16_t {};

/// `row` lays children side by side (C-x 3), `column` stacks them (C-x 2).
enum class Axis : std::uint8_t { row, column };

/// A buffer position. `col` counts code points, not bytes.
struct Pos {
    int line = 0;
    int col  = 0;
    constexpr auto operator<=>(const Pos&) const = default;
};

/// Half-open [beg, end). May be given in either order; use ordered().
struct Range {
    Pos beg, end;
    [[nodiscard]] constexpr Range ordered() const noexcept {
        return beg <= end ? *this : Range{end, beg};
    }
    [[nodiscard]] constexpr bool empty() const noexcept { return beg == end; }
    constexpr bool operator==(const Range&) const = default;
};

inline constexpr int kEol = std::numeric_limits<int>::max() / 2;

/// The code-point span [first, last) a range covers on `line`, or {0,0}.
/// `last == kEol` means "through the end of the line and beyond".
struct ColSpan { int first = 0, last = 0; };
[[nodiscard]] constexpr ColSpan span_on(Range r, int line) noexcept {
    r = r.ordered();
    if (line < r.beg.line || line > r.end.line) return {};
    const int a = line == r.beg.line ? r.beg.col : 0;
    const int b = line == r.end.line ? r.end.col : kEol;
    return b > a ? ColSpan{a, b} : ColSpan{};
}

/// A size in terminal cells.
struct Extent {
    int w = 0, h = 0;
    constexpr bool operator==(const Extent&) const = default;
};

} // namespace eemacs::tui
