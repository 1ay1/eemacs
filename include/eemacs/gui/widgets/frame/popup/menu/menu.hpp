#pragma once
// Frame › Popup › Menu
//
// A dropdown (from the MenuBar) or context menu (mouse-3). Entries are a sum
// type — item, separator, section header — and an item's check state is its
// own sum (none / toggle / radio), so it cannot be "checked radio toggle".
// Items are `target::MenuItem{menu, i}`: hover lights, click activates;
// disabled items are drawn but have no target. One taller than the window
// scrolls, with an arrow under it while there is more.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/popup/menu/menu_item/menu_item.hpp>

namespace eemacs::gui {

namespace menu {
struct Separator {};
struct Header { std::string label; };
using Entry = std::variant<Item, Separator, Header>;
} // namespace menu

struct Menu {
    Look                     look{};
    MenuId                   id{};
    std::vector<menu::Entry> entries;
    std::optional<int>       selected;   // keyboard selection
    std::shared_ptr<mayag::ScrollState> scroll;

    /// Scroll `s` so that entry `k` is in sight.
    static void reveal(const std::vector<menu::Entry>& entries, int k, const Look& l, mayag::ScrollState& s);

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
