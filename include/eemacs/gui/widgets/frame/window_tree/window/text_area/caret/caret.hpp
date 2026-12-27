#pragma once
// Frame › WindowTree › Window › TextArea › Caret
//
// Where typing lands. A block (the character under it shown in the window's
// colour, as wide as that character: two cells on 語 or an emoji), a bar or
// an underline in the selected window, as Settings ›
// Cursor says; in the others the same shape, quietly: a hollow box, a faint
// bar or a faint underline. It glides to where it goes (the theme's motion),
// and while it blinks off (at once, or through a short fade: Settings ›
// Cursor blinks) it still holds its place: popups at point anchor to it
// (`Cursor{window}`).

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Caret {
    Look        look{};
    WindowId    window{};
    mayag::Vec2 at{};              ///< its cell's corner, in the text area
    std::string under = " ";       ///< the character it is on (a block shows it)
    int         cells = 1;         ///< the cells that character takes
    bool        selected = true;   ///< its window has the keys
    float       glow = 1.0f;       ///< how lit: 0 in the dark half of a blink, between the two while it fades

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
