#pragma once
// Frame › Popup › Chooser › ChoiceCard
//
// One answer to a question that must be answered: an icon, a title, what
// choosing it means, and a few points in its favour. The chosen one wears
// the accent's edge. `ChooserOption{index}`.

#include <cstdint>
#include <string>
#include <vector>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ChoiceCard {
    struct Option {
        mayag::dsl::Icon         icon = mayag::dsl::Icon::star;
        std::string              title;
        std::string              summary;
        std::vector<std::string> points;   // short bullets: what you get
    };

    Look         look{};
    std::uint8_t index = 0;
    Option       option{};
    bool         selected = false;
    float        width = 300;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
