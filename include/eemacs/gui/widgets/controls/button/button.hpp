#pragma once
// controls › Button
//
// A worded button. `primary` is the one that is the point of its panel
// (Commit); the others stay quiet until the pointer is on them. It gives a
// little when pressed, and says what it does to assistive tools.

#include <optional>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Button {
    Look                            look{};
    std::string                     text;
    Target                          target;
    bool                            primary = false;
    bool                            grow = false;     ///< take the room its row has left
    bool                            enabled = true;
    std::optional<mayag::dsl::Icon> icon;             ///< before the words
    float                           height = 0;       ///< 0: the look's control height
    std::string                     tip, keys;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
