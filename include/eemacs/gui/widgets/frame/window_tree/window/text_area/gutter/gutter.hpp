#pragma once
// Frame › WindowTree › Window › TextArea › Gutter
//
// Fringe + line numbers (display-line-numbers-mode, relative by default):
// rounded VCS bars at the left edge, a diagnostic dot or a breakpoint, the
// number right-aligned on the code grid, the current line's number in the
// accent. Scrolls in lockstep with the text (it reads the same offset).
// Mouse: `target::Gutter` (click a number = select the line).

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

#include <eemacs/core/display.hpp>

namespace eemacs::gui {

/// A Lisp margin / fringe mark as drawn (the gutter's left column; the text
/// area's right edge for right-side ones).
[[nodiscard]] Node mark_node(const eemacs::core::WindowView::Mark& mk, const eemacs::core::FaceSet* faces, const Look& l,
                             float w, float ht);

struct Gutter {
    WindowId window{};
    Look     look{};
    int      total_lines = 0;
    int      current_line = 0;
    int      first = 0, last = 0;   // visible rows [first, last)
    float    frac = 0;              // pixels of line `first` scrolled above the view
    float    height_px = 0;         // the text viewport's height
    LineNumbers                     numbers = LineNumbers::absolute;
    std::vector<FringeAt>           fringe;
    bool                            all_new = false;   // every line is marked added
    const std::vector<std::pair<int, int>>* debug = nullptr;   // the debugger's marks (WindowView::debug); null: no breakpoints here
    const std::vector<std::pair<int, bool>>* folds = nullptr;   // lines with a fold arrow, and whether folded
    const std::vector<Diagnostic>*  diagnostics = nullptr;
    bool     active = true;
    const eemacs::core::DisplayMap* display = nullptr;   // folded lines take no row
    /// Lisp's left margin / fringe marks, drawn in the marker column (a line
    /// with one shows it instead of the native problem dot).
    const std::vector<eemacs::core::WindowView::Mark>* marks = nullptr;
    const eemacs::core::FaceSet*                       faces = nullptr;
    int                                                left_margin = 0;   // Lisp's margin area: margin text goes there
    /// The lines pinned at the top of the text (StickyLines): their numbers
    /// pin with them, on `ground`.
    const std::vector<int>* sticky = nullptr;
    mayag::var::Token       ground = face::bg_window;

    [[nodiscard]] float px_width() const noexcept;
    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
