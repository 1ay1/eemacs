#pragma once
// Frame › WindowTree › Window › TextArea › Gutter
//
// Fringe + line numbers (display-line-numbers-mode, relative by default):
// rounded VCS bars at the left edge, a diagnostic dot or a breakpoint, the
// number right-aligned on the code grid, the current line's number in the
// accent. Scrolls in lockstep with the text (it reads the same offset).
// Mouse: `target::Gutter` (click a number = select the line).

#include "../../../../../core/look.hpp"
#include "../../../../../core/widget.hpp"
#include "../props.hpp"

#include <eemacs/core/display.hpp>

namespace eemacs::gui {

struct Gutter {
    WindowId window{};
    Look     look{};
    int      total_lines = 0;
    int      current_line = 0;
    int      first = 0, last = 0;   // visible rows [first, last)
    float    frac = 0;              // pixels of line `first` scrolled above the view
    float    height_px = 0;         // the text viewport's height
    LineNumbers                     numbers = LineNumbers::relative;
    std::vector<FringeAt>           fringe;
    const std::vector<Diagnostic>*  diagnostics = nullptr;
    bool     active = true;
    const eemacs::core::DisplayMap* display = nullptr;   // folded lines take no row

    [[nodiscard]] float px_width() const noexcept;
    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
