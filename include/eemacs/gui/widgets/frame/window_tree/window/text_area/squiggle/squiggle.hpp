#pragma once
// frame › window_tree › window › text_area › Squiggle
//
// The wavy line under a problem, crisp at any scale: every wave the same and
// starting in phase, so those of neighbouring words line up.

#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Squiggle {
    mayag::var::Token ink = face::fg_error;
    mayag::Vec2       at{};       ///< its left end, in the text area
    float             width = 0;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
