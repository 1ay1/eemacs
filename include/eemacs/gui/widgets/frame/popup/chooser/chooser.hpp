#pragma once
// Frame › Popup › Chooser
//
// A centred modal over the dimmed frame: a title, one line of context, and
// a few large option cards (icon, name, what it means, a couple of bullet
// points). First run asks "I'm new to Emacs / I know Emacs" with it. The
// selected card is lit; Enter or a click picks it.
//
// Targets: `ChooserOption{i}`, `Backdrop{}` (the dimmed strip).

#include <string>
#include <vector>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/popup/chooser/choice_card/choice_card.hpp>

namespace eemacs::gui {

struct Chooser {
    using Option = ChoiceCard::Option;

    Look                look{};
    std::string         title;
    std::string         subtitle;
    std::vector<Option> options;
    int                 selected = 0;
    std::string         hint;          // footer: "You can change this any time in Settings"
    float               window_w = 0;  // set by the Frame

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
