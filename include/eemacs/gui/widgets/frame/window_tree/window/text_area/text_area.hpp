#pragma once
// Frame › WindowTree › Window › TextArea
//
// The body of a window: Gutter │ text │ ScrollBar, drawn on the monospace
// cell grid in pixels. Only the visible rows are built (a 100k-line buffer
// costs the same per frame as a 50-line one); scrolling is pixel-precise
// with momentum (mayag's ScrollState, owned by the model).
//
// Layers, back to front: hl-line band, fill-column rule, indent guides,
// occurrence/match/paren highlights (the current match on top), the region
// (one shape, Zed-style) with its whitespace marked, trailing whitespace,
// syntax-coloured text, the veil over unused code, diagnostic underlines and
// inline (sideline) messages, the cursor — a filled block in the selected
// window, a hollow box in the others (cursor-in-non-selected-windows),
// which springs to its new position — and the pinned scope lines
// (StickyLines) over it all.
//
// Mouse: the text is `target::TextArea{window}`; `pos_at` maps its local
// point to a buffer position. The cursor box is `target::Cursor{window}`,
// which popups at point (corfu, eldoc) anchor to.

#include <utility>

#include <eemacs/core/display.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/gutter/gutter.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/minimap/minimap.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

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
    /// plus Lisp's left margin (window-margins) when there is one, less what
    /// is scrolled away to the left (so it can be negative).
    [[nodiscard]] static float text_x(const Viewport& vp, const Look& l) noexcept {
        return kTextX + static_cast<float>(vp.left_margin) * l.cell_w - vp.left;
    }

    /// Buffer position under a point local to the text column.
    /// With Lisp's display map, folded lines take no row and display /
    /// overlay strings shift the columns after them.
    [[nodiscard]] static Pos pos_at(const Text& t, const eemacs::core::LineScroll& s, const Look& l,
                                    mayag::Vec2 local, const eemacs::core::DisplayMap* dm = nullptr,
                                    float text_left = kTextX) noexcept;
    /// Scroll a code view by `dy` pixels (positive: towards the end of the file).
    static void scroll(Viewport& vp, float dy, const Look& l) noexcept;
    /// What the window shows, wrapped to its width when `vp.wrap` (null: just the text).
    [[nodiscard]] static const eemacs::core::DisplayMap* shown(const Viewport& vp, const Look& l);
    /// How many cells a wrapped row holds.
    [[nodiscard]] static int wrap_columns(const Viewport& vp, const Look& l) noexcept;
    /// Where `p` is, from the text column's top left (its row's top).
    [[nodiscard]] static mayag::Vec2 place(const Viewport& vp, const Look& l, Pos p);
    /// Scroll it sideways by `dx` pixels (positive: towards the lines' ends).
    static void scroll_sideways(Viewport& vp, float dx, const Look& l);
    /// How far it can go: 0 when every line on screen fits.
    [[nodiscard]] static float max_left(const Viewport& vp, const Look& l);
    /// Scroll sideways as little as possible so `vp.point` is on screen.
    static void reveal_column(Viewport& vp, const Look& l);
    static constexpr float kSideBar = 12.0f;   // the sideways bar's height
    /// A pane has the minimap when its text and the map together are wider than this.
    static constexpr float kMinimapFrom = 420.0f + Minimap::kWidth;
    /// Its thumb, (x, width), in a view this wide with `most` to scroll.
    [[nodiscard]] static std::pair<float, float> side_thumb(float view_w, float left, float most) noexcept;
    /// Centre the thumb under the pointer at bar-local `x`.
    static void drag_side_bar(Viewport& vp, float x, const Look& l);
    /// Put `line` about a third of the way down the view (search, problems).
    static void center_on(Viewport& vp, int line, const Look& l) noexcept;
    /// Scroll as little as possible so `vp.point` is on screen, with a margin;
    /// a jump far out of view lands in the middle (`centre`: any jump out of view does).
    static void reveal(Viewport& vp, const Look& l, bool centre = false) noexcept;
    /// The view's height in pixels as layout measured it (a guess before the first frame).
    [[nodiscard]] static float view_height(const Viewport& vp) noexcept;
};

} // namespace eemacs::gui
