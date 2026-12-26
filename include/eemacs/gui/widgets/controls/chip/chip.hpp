#pragma once
// controls › Chip
//
// A small clickable thing in a bar: a status segment, a breadcrumb, a menu's
// title, "+3 more". Whatever it holds (words, an icon and words) is given to
// view(); the chip is the hit area, the wash under the pointer, the tooltip.

#include <optional>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Chip {
    Look                  look{};
    std::optional<Target> target;
    std::string           tip, keys;       ///< its tooltip, and the shortcut shown in it
    float                 height = 0;      ///< 0: as tall as what it holds
    float                 pad_x = 8, pad_y = 0;
    bool                  selected = false;   ///< it is the open one (a menu's title)
    std::string           label;           ///< for assistive tools ("" = unnamed)
    mayag::a11y::Role     role = mayag::a11y::Role::button;

    [[nodiscard]] Node view(const Ctx& c, Node content) const;
};

} // namespace eemacs::gui
