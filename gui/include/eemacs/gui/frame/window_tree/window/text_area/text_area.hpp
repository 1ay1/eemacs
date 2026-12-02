#pragma once
// Frame › WindowTree › Window › TextArea
//
// The body of a window: Gutter │ text │ ScrollBar, drawn on the monospace
// cell grid in pixels. Only the visible rows are built (a 100k-line buffer
// costs the same per frame as a 50-line one); scrolling is pixel-precise
// with momentum (mayag's ScrollState, owned by the model).
//
// Layers, back to front: hl-line band, fill-column rule, indent guides,
// lazy/match/paren highlights, the region (rounded per line, Zed-style),
// trailing whitespace, syntax-coloured text, diagnostic underlines and
// inline (sideline) messages, and the cursor — a filled block in the
// selected window, a hollow box in the others
// (cursor-in-non-selected-windows), which springs to its new position.
//
// Mouse: the text is `target::TextArea{window}`; `pos_at` maps its local
// point to a buffer position. The cursor box is `target::Cursor{window}`,
// which popups at point (corfu, eldoc) anchor to.

#include <eemacs/core/display.hpp>
#include "../../../../core/look.hpp"
#include "../../../../core/widget.hpp"
#include "gutter/gutter.hpp"
#include "props.hpp"
#include "scroll_bar/scroll_bar.hpp"

namespace eemacs::gui {

struct TextArea {
    WindowId window{};
    Look     look{};
    bool     selected = true;
    Viewport vp{};
    Display  display{};

    [[nodiscard]] Node view(const Ctx& c) const;

    static constexpr float kTextX = 6.0f;   // left padding inside the text column
    /// Where column 0 of the text starts in the text column: the padding,
    /// plus Lisp's left margin (window-margins) when there is one.
    [[nodiscard]] static float text_x(const Viewport& vp, const Look& l) noexcept {
        return kTextX + static_cast<float>(vp.left_margin) * l.cell_w;
    }

    /// Buffer position under a point local to the text column.
    /// With Lisp's display map, folded lines take no row and display /
    /// overlay strings shift the columns after them.
    [[nodiscard]] static Pos pos_at(const Text& t, const eemacs::core::LineScroll& s, const Look& l,
                                    mayag::Vec2 local, const eemacs::core::DisplayMap* dm = nullptr,
                                    int left_margin = 0) noexcept;
    /// Scroll a code view by `dy` pixels (positive: towards the end of the file).
    static void scroll(Viewport& vp, float dy, const Look& l) noexcept;
    /// Put `line` about a third of the way down the view (search, problems).
    static void center_on(Viewport& vp, int line, const Look& l) noexcept;
    /// Scroll as little as possible so `vp.point` is on screen, with a margin.
    static void reveal(Viewport& vp, const Look& l) noexcept;
    /// The view's height in pixels as layout measured it (a guess before the first frame).
    [[nodiscard]] static float view_height(const Viewport& vp) noexcept;
};

} // namespace eemacs::gui
