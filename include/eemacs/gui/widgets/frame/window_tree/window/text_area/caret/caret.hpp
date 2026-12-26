#pragma once
// Frame › WindowTree › Window › TextArea › Caret
//
// Where typing lands. A block (the character under it shown in the window's
// colour), a bar or an underline in the selected window, as Settings ›
// Cursor says; a hollow box in the others. It glides to where it goes
// (the theme's motion), and while it blinks off it still holds its place:
// popups at point anchor to it (`Cursor{window}`).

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
    bool        selected = true;   ///< its window has the keys
    bool        lit = true;        ///< off: the dark half of a blink

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
