#pragma once
// Frame › Popup › Menu › MenuItem
//
// One item of a menu: a tick or a radio mark when the menu has any, its
// name, its shortcut at the right, an arrow when it opens another menu.
// The keyboard's item is filled; one that can't be used is faint and still.
// `MenuItem{menu, index}`.

#include <cstdint>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

namespace menu {
enum class Check : std::uint8_t { none, off, on, radio_off, radio_on };
struct Item {
    std::string label;
    std::string keys;      // "C-x C-f"
    bool        enabled = true;
    Check       check = Check::none;
    bool        submenu = false;
};
} // namespace menu

struct MenuItem {
    Look         look{};
    MenuId       menu{};
    std::uint8_t index = 0;
    menu::Item   item{};
    bool         selected = false;   ///< the keyboard is on it
    bool         marks = false;      ///< the menu has a column of ticks: keep its room

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
