#pragma once
// Frame › WindowTree › Window › TextArea › Selection
//
// What is selected, as ONE shape: a rect a row, joined where they meet, so
// only the shape's outer corners are rounded (a pill a line reads as a stack
// of separate things, and leaves notches between rows). Where a longer row
// meets a shorter one, the inside corner is eased too.

#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Selection {
    /// One row's part, in the text area's pixels; rows come top to bottom.
    struct Span { float x = 0, y = 0, w = 0; };

    Look              look{};
    std::vector<Span> spans;
    mayag::Vec2       area{};                  ///< the text area's size
    mayag::var::Token ink = face::region;
    mayag::var::Token ground = face::bg_window;   ///< what is behind it (an inside corner is cut from this)
    /// The row the current-line highlight is on (its y; < 0: none), and its colour.
    float             lit_y = -1;
    mayag::var::Token lit = face::hl_line;
    float             radius = 4;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
