#pragma once
// frame › popup › DropZone
//
// Where what is being dragged (a file's tab, a file from the project panel)
// would land if let go now, drawn over the pane the pointer is on: the half
// of it a new pane would take, the whole of it when the tab would join the
// tabs there, or a mark between two tabs when it would go between them.
// Clicks pass through it.
//
// The geometry is here too (where_at, area), so the frame that draws the
// zone and the release that acts on it cannot disagree.

#include <cstdint>
#include <string_view>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct DropZone {
    enum class Where : std::uint8_t {
        centre,   ///< among the pane's tabs, shown
        left, right, above, below,   ///< a new pane on that side of it
        strip,    ///< between two of its tabs
    };

    Look        look{};
    Where       where = Where::centre;
    mayag::Vec2 size{};   ///< of what is drawn: area()'s

    /// Near an edge of the pane means a new pane on that side: this much of
    /// its width or height, from the edge.
    static constexpr float kEdge = 0.24f;
    static constexpr float kMark = 3.0f;   ///< a strip mark's width

    /// What a drop at `p` means, for a pane at `pane` (tabs to mode line)
    /// whose tab strip is `tab_h` tall: the strip, the nearest edge within
    /// kEdge, else the middle.
    [[nodiscard]] static Where where_at(const mayag::Rect& pane, mayag::Vec2 p, float tab_h) noexcept;
    /// The part of `pane` to light for `where` (a strip's mark is at
    /// `mark_x`, between two tabs).
    [[nodiscard]] static mayag::Rect area(const mayag::Rect& pane, Where where, float tab_h, float mark_x = 0) noexcept;
    /// Lisp's name for a side (`split-window`'s); "" for centre and strip.
    [[nodiscard]] static std::string_view side(Where where) noexcept;

    [[nodiscard]] Node view(const Ctx& c) const;
    [[nodiscard]] mayag::Vec2 extent(const Ctx&) const { return size; }
};

} // namespace eemacs::gui
