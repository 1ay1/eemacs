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

/// A tree's row, `depth` folders (or definitions) in: a line down from each
/// one it is inside, under that one's arrow or tile (`at`: how far in that is),
/// running on through the gap to the next row.
struct TreeGuides {
    int   depth = 0;
    float indent = 14, row_h = 24, gap = 7, at = 6;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
