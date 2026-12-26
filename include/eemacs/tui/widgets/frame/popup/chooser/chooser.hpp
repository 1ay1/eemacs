#pragma once
// Frame › Popup › Chooser
//
// A centred dialog over the frame: a title, one line of context, and a few
// option cards side by side (title, summary, ✓ bullets), the selected one
// framed in the accent. First run asks "I'm new to Emacs / I know Emacs"
// with it. ←/→ move, Enter or a click picks.
//
// Targets: `ChooserOption{i}`.

#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct Chooser : widget {
    struct Option {
        std::string              title;
        std::string              summary;
        std::vector<std::string> points;
    };

    std::string         title;
    std::string         subtitle;
    std::vector<Option> options;
    int                 selected = 0;
    std::string         hint;          // footer, left: "You can switch any time in Settings."
    std::string         keys_hint;     // footer, right: "←→ choose · Enter continue"
    int                 card_w = 34;   // one option card's width (the frame sets it from the screen)
    Interaction         ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
};

} // namespace eemacs::tui
