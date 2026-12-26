#pragma once
// eemacs::gui — geometry & identity vocabulary shared by every widget.
//
// Identities are distinct ENUM types, not ints: a WindowId cannot be passed
// where a SplitId is expected, and neither converts to an index by accident.

#include <compare>
#include <cstdint>
#include <limits>

namespace eemacs::gui {

enum class WindowId : std::uint16_t {};
enum class SplitId  : std::uint16_t {};
enum class MenuId   : std::uint8_t {};
inline constexpr MenuId kContextMenu{0xFF};
inline constexpr MenuId kLispMenu{0xFC};
inline constexpr std::uint8_t kLispMenuBarFirst = 0x40;   // MenuId of Lisp's i-th extra menu-bar title: 0x40 + i   // a menu Lisp built from a keymap (context-menu-mode ...)
inline constexpr MenuId kTreeMenu{0xFE};      // right-click on the project panel
inline constexpr MenuId kChangeMenu{0xFD};    // right-click on a gutter change mark

/// `row` lays children side by side (C-x 3), `column` stacks them (C-x 2).
enum class Axis : std::uint8_t { row, column };

/// A buffer position. `col` counts code points, not bytes.
struct Pos {
    int line = 0;
    int col  = 0;
    constexpr auto operator<=>(const Pos&) const = default;
};

/// Half-open [beg, end), in either order; use ordered().
struct Range {
    Pos beg, end;
    [[nodiscard]] constexpr Range ordered() const noexcept {
        return beg <= end ? *this : Range{end, beg};
    }
    [[nodiscard]] constexpr bool empty() const noexcept { return beg == end; }
    constexpr bool operator==(const Range&) const = default;
};

inline constexpr int kEol = std::numeric_limits<int>::max() / 2;

/// The code-point span [first, last) a range covers on `line`.
/// `last == kEol` means "through the end of the line".
struct ColSpan {
    int first = 0, last = 0;
    [[nodiscard]] constexpr bool empty() const noexcept { return last <= first; }
};
[[nodiscard]] constexpr ColSpan span_on(Range r, int line) noexcept {
    r = r.ordered();
    if (line < r.beg.line || line > r.end.line) return {};
    const int a = line == r.beg.line ? r.beg.col : 0;
    const int b = line == r.end.line ? r.end.col : kEol;
    return b > a ? ColSpan{a, b} : ColSpan{};
}

} // namespace eemacs::gui
