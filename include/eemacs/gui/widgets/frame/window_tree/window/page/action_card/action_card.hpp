#pragma once
// Frame › WindowTree › Window › Page › ActionCard
//
// One thing to do from the start page: an icon, what it is, a line about
// it, and its shortcut as a key cap. The whole card is the button
// (`PageAction{window, index}`).

#include <cstdint>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ActionCard {
    struct Action {
        mayag::dsl::Icon icon = mayag::dsl::Icon::command;
        std::string      title;
        std::string      summary;
        std::string      keys;   // a key cap, "" for none
    };

    Look         look{};
    WindowId     window{};
    std::uint8_t index = 0;
    Action       action{};
    float        width = 320;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
