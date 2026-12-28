#pragma once
// controls › ListRow
//
// A row of a list — a file in the tree, a change in the git panel, a menu's
// item, a candidate. Every list in the window is made of these, so they
// share one height (the look's), one wash under the pointer, one fill for
// the chosen row and one tint for the row the keyboard is on.
//
// What the row holds (its cells, left to right) is given to view().

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ListRow {
    Look                  look{};
    std::optional<Target> target;          ///< what a click on it is
    float                 height = 0;      ///< 0: the look's row height
    float                 gap = 6;         ///< between its cells
    float                 pad_l = 10, pad_r = 8;
    float                 width = 0;       ///< > 0: exactly this wide, its cells clipped
    bool                  selected = false;   ///< the chosen one: filled
    bool                  lit = false;        ///< the keyboard is on it: tinted
    bool                  ring = false;       ///< its menu is open: an accent edge
    bool                  floats = false;     ///< in a popup: the chosen one is lifted, not filled (sheet::pick)
    bool                  enabled = true;     ///< off: faint, and nothing happens
    std::string           label;           ///< for assistive tools
    mayag::a11y::Role     role = mayag::a11y::Role::list_item;
    std::string           tip;

    [[nodiscard]] Node view(const Ctx& c, std::vector<Node> cells) const;
};

} // namespace eemacs::gui
