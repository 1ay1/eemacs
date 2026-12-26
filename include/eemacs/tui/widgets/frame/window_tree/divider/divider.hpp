#pragma once
// Frame › WindowTree › Divider
//
// The vertical border between side-by-side windows (C-x 3). It is a real
// mouse target: hover lights it up, dragging it re-weights the split.
// Stacked windows (C-x 2) need no divider — the upper window's mode line
// is the separator, and dragging THAT resizes (target::ModeLine), exactly
// like Emacs.

#include <cstdint>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct Divider : widget {
    SplitId      split{};
    std::uint8_t index = 0;
    Interaction  ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
