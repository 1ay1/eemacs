#pragma once
// Frame › MenuBar
//
// menu-bar-mode, the modern way: an Emacs logo, the menu titles, and a
// right-aligned status. Each title is `target::MenuTitle{id}`; the open
// menu's title is inverted and its dropdown (popup::Menu) is anchored
// under it by the Frame. Hovering a title while a menu is open switches
// to it (menu "tracking"), like every desktop menu bar.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

struct MenuBar : widget {
    std::vector<std::string> titles;     // MenuId{i} == titles[i]
    std::optional<MenuId>    open;
    std::string              status;     // right edge (e.g. clock / project)
    Interaction              ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
