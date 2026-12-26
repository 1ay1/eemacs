#pragma once
// Frame › Popup › Menu
//
// A dropdown (from the MenuBar) or context menu (mouse-3). Entries are a
// sum type — an item, a separator, or a section header — and an item's
// check state is its own sum (none / toggle / radio) rather than a pair of
// bools that could disagree. Items are `target::MenuItem{menu, i}`: hover
// selects, click activates; disabled items are inert.

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace menu {
enum class Check : std::uint8_t { none, off, on, radio_off, radio_on };
struct Item {
    std::string label;
    std::string keys;          // "C-x C-f"
    bool        enabled = true;
    Check       check = Check::none;
    bool        submenu = false;
};
struct Separator {};
struct Header { std::string label; };
using Entry = std::variant<Item, Separator, Header>;
} // namespace menu

struct Menu : widget {
    MenuId                   id{};
    std::vector<menu::Entry> entries;
    std::optional<int>       selected;   // keyboard selection
    Interaction              ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
};

} // namespace eemacs::tui
