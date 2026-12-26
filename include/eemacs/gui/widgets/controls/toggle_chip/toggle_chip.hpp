#pragma once
// controls › ToggleChip
//
// A two-letter switch in a tool bar: the find bar's Aa, W and .* — lit while
// it is on.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ToggleChip {
    Look        look{};
    std::string face;    ///< what it shows: "Aa"
    bool        on = false;
    Target      target;
    std::string tip, keys;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
