#pragma once
// Frame › MenuBar
//
// The frame's title row: an eemacs mark, the menu titles (the open one is
// lit; hovering another title while a menu is open switches to it — menu
// tracking), a command-palette pill in the middle (`M-x`, click to run a
// command) and the theme on the right.
// Targets: `MenuTitle{id}`, `CommandSearch{}`.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct MenuBar {
    Look                     look{};
    std::vector<std::string> titles;
    std::vector<MenuId>      ids;      // titles[i]'s MenuId (empty: MenuId{i})
    std::optional<MenuId>    open;
    std::string              status;   // right edge (theme / project)
    std::string              search_keys = "M-x";               // key cap in the pill
    std::string              search_hint = "Search commands";   // placeholder
    bool                     search = true;                     // show the pill at all

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
