#pragma once
// frame › window_tree › window › text_area › ExtraCaret
//
// One of several cursors (Ctrl+D, Alt+click): the caret's shape where it is,
// blinking with the one typed at. A block lets its letter show through, as
// the text is drawn over it.

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ExtraCaret {
    Look        look{};
    mayag::Vec2 at{};          ///< its cell's corner, in the text area
    float       glow = 1.0f;   ///< how lit: 0 in the dark half of a blink

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
