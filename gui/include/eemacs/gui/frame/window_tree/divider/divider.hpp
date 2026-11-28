#pragma once
// Frame › WindowTree › Divider
//
// The border between side-by-side windows (C-x 3): a hairline in a 5 px hit
// area that thickens into the accent under the pointer and while dragged.
// Stacked windows (C-x 2) need none — the upper mode line is the seam, and
// dragging it resizes (target::ModeLine), exactly like Emacs.

#include <cstdint>

#include "../../../core/widget.hpp"

namespace eemacs::gui {

struct Divider {
    SplitId      split{};
    std::uint8_t index = 0;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
