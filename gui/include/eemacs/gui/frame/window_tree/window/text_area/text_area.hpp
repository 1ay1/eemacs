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

    /// Buffer position under a point local to the text column.
    [[nodiscard]] static Pos pos_at(const Text& t, const mayag::ScrollState& s, const Look& l,
                                    mayag::Vec2 local) noexcept;
};

} // namespace eemacs::gui
