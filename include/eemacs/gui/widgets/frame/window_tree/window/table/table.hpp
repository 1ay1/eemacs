#pragma once
// Frame › WindowTree › Window › Table
//
// Comma or tab separated text as rows and columns: the names stay at the top,
// the rows' numbers at the left, and only what is in sight is ever cut from
// the text, so a million rows scroll as ten do. Under it the cell picked, in
// full, and what its column (or what is chosen) comes to.
//
// Drawn on one canvas: where a point is, `at` says. Target: `TextArea{window}`.

#include <memory>
#include <string>

#include <mayag/mayag.hpp>

#include <eemacs/core/sheet.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

namespace eemacs::gui {

/// Where a reader is in a table; the program moves it.
struct TableState {
    eemacs::core::SheetView view;
    double      top = 0;    // how far down, in rows (a float runs out of steps in a long file)
    float       left = 0;   // how far right, in pixels
    std::string find;       // what is searched for: marked in the cells
    int         find_line = -1;
    /// What the pointer holds: an edge between two names, a scroll bar's thumb, the cells it passes over.
    enum class Hold : std::uint8_t { none, edge, down, across, cells } hold = Hold::none;
    int         column = -1;       // whose edge
    float       from = 0, was = 0; // where it was taken, and what it was then
    mayag::Vec2 at{};              // where the pointer took hold
    mutable std::uint64_t made = 0;
};

struct Table {
    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<mayag::ScrollState> scroll;   // only measures the pane
    std::shared_ptr<TableState>         state;
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;

    /// What is under a point of the pane.
    struct Hit {
        enum class Kind : std::uint8_t { nothing, cell, name, edge, number, down, across } kind = Kind::nothing;   // name: a column's; down, across: the scroll bars
        int row = 0, col = 0;
    };
    [[nodiscard]] static Hit at(const TableState& s, const Look& l, mayag::Vec2 pane, mayag::Vec2 p);
    /// Rows a page is.
    [[nodiscard]] static int page(const Look& l, mayag::Vec2 pane) noexcept;
    /// Move by pixels; to where a thumb dragged by `by` from `was` is.
    static void scroll_by(TableState& s, const Look& l, mayag::Vec2 pane, mayag::Vec2 delta);
    static void drag_thumb(TableState& s, const Look& l, mayag::Vec2 pane, bool down, float was, float by);
    /// Bring the cell picked into sight, if it isn't.
    static void reveal(TableState& s, const Look& l, mayag::Vec2 pane);
    /// A column's width in cells after its edge was dragged by `by` pixels from `was`.
    [[nodiscard]] static int widened(const Look& l, float was, float by) noexcept;
};

} // namespace eemacs::gui
