#pragma once
// controls › Resizer
//
// The edge two things share, and the handle that moves it: a hairline in a
// strip wide enough to catch (5 px), which thickens into the accent under
// the pointer and shows the resize cursor. Between side-by-side panes it
// stands (Axis::row); between stacked ones, and over the bottom panel, it
// lies down (Axis::column). The project panel's inner edge is one too, so
// every panel in the window is sized by dragging its edge.
//
// A press on it starts a drag (`target`); a double click puts the sizes back.

#include <string>

#include <eemacs/gui/core/geometry.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Resizer {
    Axis              axis = Axis::row;   ///< how the two things are laid out (row: side by side)
    Target            target;
    std::string       tip = "Drag to resize \u2014 double-click: balance";
    mayag::var::Token ground = face::bg_frame;   ///< what the strip is painted in around the line
    float             line = 2;                  ///< the hairline's thickness (a stacked one is always 1)
    /// Where in the strip the line is drawn: against one side for a panel's
    /// edge (the strip is the panel's colour, the line meets its neighbour).
    mayag::Justify    line_at = mayag::Justify::center;

    static constexpr float kThickness = 5;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
