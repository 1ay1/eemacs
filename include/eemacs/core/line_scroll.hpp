#pragma once
// eemacs::core — where a code view is scrolled to, as Emacs keeps it: the
// first visible line (window-start) and how far that line has scrolled up
// out of view in pixels (vscroll).
//
// Not an absolute pixel offset. A float offset into a long file loses its
// fraction: at a million lines (~11,000,000 px) a float steps 1 px at a
// time, at ten million 8 px, and text placed at offset-relative positions
// jitters and blurs. Here every position on screen is (line - top) * h -
// frac: a small number, exact, whatever the file's length.

#include <algorithm>
#include <cmath>

namespace eemacs::core {

struct LineScroll {
    int   top = 0;      // the first line (partly) visible
    float frac = 0;     // pixels of `top` above the viewport, in [0, line height)

    friend constexpr bool operator==(LineScroll, LineScroll) = default;

    /// The furthest scroll: the last line may sit `tail` lines from the top
    /// (scroll past the end, so the end of a file can be read at eye level).
    [[nodiscard]] static constexpr int last_top(int lines, int tail = 3) noexcept { return std::max(0, lines - tail); }

    /// Scroll by `dy` pixels (positive: towards the end), clamped.
    constexpr void by(float dy, float line_h, int lines) noexcept {
        if (line_h <= 0) return;
        double px = static_cast<double>(frac) + dy;   // relative to the start of `top`: small
        const double whole = std::floor(px / line_h);
        top += static_cast<int>(whole);
        px -= whole * line_h;
        frac = static_cast<float>(px);
        clamp(lines);
    }
    /// Show `line` at the top (`frac` pixels of it above the viewport).
    constexpr void to(int line, int lines, float f = 0) noexcept {
        top = line;
        frac = f;
        clamp(lines);
    }
    constexpr void clamp(int lines) noexcept {
        const int last = last_top(lines);
        if (top < 0) { top = 0; frac = 0; }
        if (top >= last) { top = last; frac = 0; }
        if (frac < 0) frac = 0;
    }

    /// The viewport-relative y of line `li`'s top (meaningful for lines near
    /// the screen; computed in double so far lines don't round oddly).
    [[nodiscard]] constexpr float y_of(int li, float line_h) const noexcept {
        return static_cast<float>(static_cast<double>(li - top) * line_h - frac);
    }
    /// Keep `line` (point) in view of `rows` visible rows, `scroll-margin'
    /// style: up to 3 lines (a quarter of the view) of context on either side.
    /// What redisplay does after a command moves point; both frontends use it.
    /// A step off the edge scrolls by that step; a jump to somewhere else
    /// (more than half a view past the edge: go to line, a definition, the
    /// file's other end) lands in the middle, with its context around it.
    /// `centre`: so does any line not already in view (a search's match).
    constexpr void reveal(int line, int rows, int lines, bool centre = false) noexcept {
        rows = std::max(1, rows);
        const int margin = std::min(3, rows / 4);
        const int off = line < top ? top - line : line >= top + rows ? line - (top + rows - 1) : 0;
        if (off > (centre ? 0 : rows / 2)) to(std::max(0, line - rows / 2), lines);
        else if (line < top + margin) to(std::max(0, line - margin), lines);
        else if (line >= top + rows - margin) to(line - rows + margin + 1, lines);
    }
    /// The line under viewport-relative `y` (may be past the end: clamp it).
    [[nodiscard]] int line_at(float y, float line_h) const noexcept {
        if (line_h <= 0) return top;
        return top + static_cast<int>(std::floor((static_cast<double>(y) + frac) / line_h));
    }
    /// Lines that fit in `height` pixels from the top (partly shown included).
    [[nodiscard]] int visible(float height, float line_h) const noexcept {
        if (line_h <= 0) return 0;
        return static_cast<int>(std::ceil((static_cast<double>(height) + frac) / line_h));
    }
    /// How far through the file, 0..1 (the scroll bar's thumb position).
    [[nodiscard]] double progress(int lines, float line_h) const noexcept {
        const int last = last_top(lines);
        if (last <= 0 || line_h <= 0) return 0;
        return std::clamp((top + static_cast<double>(frac) / line_h) / last, 0.0, 1.0);
    }
    /// The scroll at `p` (0..1) through the file (dragging the thumb).
    [[nodiscard]] static LineScroll at_progress(double p, int lines, float line_h) noexcept {
        const double pos = std::clamp(p, 0.0, 1.0) * last_top(lines);
        LineScroll s{static_cast<int>(std::floor(pos)), static_cast<float>((pos - std::floor(pos)) * line_h)};
        s.clamp(lines);
        return s;
    }
};

}  // namespace eemacs::core
