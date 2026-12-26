#pragma once
// Frame › WindowTree › Window › Page › SearchBox
//
// A page's search field: what is typed on the page lands here. A magnifier,
// the text with its caret (or a hint while empty), and a count at the right.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct SearchBox {
    struct Search {
        std::string text, placeholder;
        std::string count;   // right of the box: "12 extensions"
        std::string note;    // under it: what just happened
    };

    Look   look{};
    Search search{};
    bool   active = true;   ///< the page has the keyboard
    float  width = 660;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
