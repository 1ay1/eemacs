#pragma once
// Frame › WindowTree › Window › Page › Footer
//
// The quiet last line of a page: a rule, a few words, and one link
// ("Coming from Emacs?  Turn on Emacs Mode →", `PageAction{window, action}`).

#include <optional>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct PageFooter {
    Look               look{};
    WindowId           window{};
    std::string        text;     ///< "Coming from Emacs?"
    std::string        link;     ///< "Turn on Emacs Mode"
    std::optional<int> action;   ///< the Action index the link runs
    float              width = 660;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
