#pragma once
// Frame › WindowTree › Divider
//
// The border between side-by-side windows (C-x 3): a hairline in a 5 px hit
// area that thickens into the accent under the pointer and while dragged.
// Stacked windows (C-x 2) need none where the upper one has a mode line — it
// is the seam, and dragging it resizes (target::ModeLine), exactly like
// Emacs. A beginner's panes have none (one status bar for the frame), so
// theirs get the same hairline lying down: the terminal panel's top edge.

#include <cstdint>

#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Divider {
    SplitId      split{};
    std::uint8_t index = 0;
    bool         stacked = false;   ///< between a pane and the one below it

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
