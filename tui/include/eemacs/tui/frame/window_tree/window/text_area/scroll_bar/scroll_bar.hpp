#pragma once
// Frame › WindowTree › Window › TextArea › ScrollBar
//
// A one-column overlay-style scroll bar: a faint track, a half-block thumb
// that lights up under the pointer / while dragged, and marks for search
// hits and diagnostics (VS Code's overview ruler, in one column). Press on
// the track jumps, drag the thumb scrolls — `target::ScrollBar`, with the
// local row → line mapping given by `line_at`.

#include <vector>

#include "../../../../../core/widget.hpp"
#include "../../../../../face/face.hpp"
#include "../../../../../input/interaction.hpp"

#include <eemacs/core/overlay.hpp>

namespace eemacs::tui {

struct ScrollMark {
    int  line = 0;
    Face face = Face::scroll_bar_mark;
};

struct ScrollBar : widget {
    WindowId                window{};
    int                     total = 0;   // lines in the buffer
    int                     top = 0;     // first visible line
    int                     rows = 0;    // visible lines == bar height
    std::vector<ScrollMark> marks;       // problems (few)
    eemacs::core::Overlays  overlays;    // search matches (any number: bucketed per row)
    Interaction             ix{};

    [[nodiscard]] Element view() const;

    struct Thumb { int beg = 0, len = 1; };
    [[nodiscard]] static Thumb thumb(int total, int top, int rows) noexcept;

    /// The `top` that puts the thumb's centre on local row `y` (click on the
    /// track / drag the thumb).
    [[nodiscard]] static int top_for(int y, int total, int rows) noexcept;
};

} // namespace eemacs::tui
