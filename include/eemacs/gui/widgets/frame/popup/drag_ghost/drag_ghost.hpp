#pragma once
// frame › popup › DragGhost
//
// What is being dragged, beside the pointer: the file's icon and name on a
// small raised card, and under them what letting go here would do ("A new
// pane on the right"). Clicks pass through it.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct DragGhost {
    Look        look{};
    std::string name;       ///< the file's
    std::string hint;       ///< what a drop here does ("": nothing)
    bool        can = true; ///< false: letting go here does nothing (the hint says why, dimmed)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
