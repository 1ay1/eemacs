#pragma once
// Frame › WindowTree › Window › Page › RecentRow
//
// A file opened lately: its icon, its name, and where it is, in one row
// (`PageRecent{window, index}`).

#include <cstdint>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct RecentRow {
    struct Recent {
        std::string name;    // "text_area.cpp"
        std::string where;   // "~/eemacs/gui/src"
    };

    Look         look{};
    WindowId     window{};
    std::uint8_t index = 0;
    Recent       file{};
    float        width = 660;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
