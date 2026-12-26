#pragma once
// controls › Hairline
//
// The line between two things: across (under a header, between rows) or down
// (between tabs). One thickness and one colour everywhere, so the window's
// structure reads as one drawing.

#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Hairline {
    bool              down = false;    ///< a vertical line (between things side by side)
    float             length = 0;      ///< 0: as long as the room it is in
    /// In a row of things (not a column, where it stretches by itself): take
    /// the room that is left (`grow`), or the row's whole width (`fill`; never
    /// in a popup, whose percentages are the window's).
    bool              grow = false, fill = false;
    mayag::var::Token ink = face::line_border;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
