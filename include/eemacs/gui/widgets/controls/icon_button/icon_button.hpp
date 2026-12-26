#pragma once
// controls › IconButton
//
// A small square button that is only its icon: a tab's ×, a pane's + and
// split, the find bar's arrows, the status bar's panel switches. It washes
// under the pointer and when pressed (sheet::icon_button), names itself to
// assistive tools, and says what it does and its shortcut in a tooltip.

#include <optional>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct IconButton {
    mayag::dsl::Icon      icon = mayag::dsl::Icon::close;
    float                 glyph = 14;        ///< the icon's size
    mayag::Vec2           box{24, 24};       ///< the button's (what the pointer hits)
    mayag::var::Token     ink = face::fg_dim;
    std::optional<Target> target;            ///< what a click on it is
    std::string           tip, keys;         ///< its tooltip, and the shortcut shown in it
    bool                  enabled = true;    ///< off: faint and still (its tooltip stays, to say what it would do)
    /// Shown only while the pointer is over the group it is in (a tab's ×):
    /// `rest` is its opacity otherwise.
    std::optional<float>  rest;
    bool                  named = true;      ///< role button and a label (off for a part of a labelled row)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
