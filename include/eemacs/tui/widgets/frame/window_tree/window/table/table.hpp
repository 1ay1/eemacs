#pragma once
// Frame › WindowTree › Window › Table
//
// Comma or tab separated text as rows and columns, in cells: the names at the
// top, the rows' numbers at the left, and under it the cell picked, in full,
// and what its column comes to. Only the rows on screen are ever cut from the
// text.
//
// Target: `TextArea{window}`, `ScrollBar{window}`.

#include <cstdint>
#include <memory>
#include <string>

#include <maya/element/element.hpp>

#include <eemacs/core/sheet.hpp>

#include <eemacs/tui/core/geometry.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/input/pointer.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

/// Where a reader is in a table.
struct TableState {
    eemacs::core::SheetView view;
    std::string find;        // what is searched for, in small letters: marked in the cells
    int         find_line = -1;

    void scroll_by(int rows) noexcept;
    void scroll_to(int row) noexcept;
    void across(int columns) noexcept;
    /// Rows of the table that show at once.
    [[nodiscard]] int height() const noexcept { return height_; }
    [[nodiscard]] int top() const noexcept { return top_; }

    struct Hit {
        enum class Kind : std::uint8_t { nothing, cell, name, number } kind = Kind::nothing;
        int row = 0, col = 0;
    };
    [[nodiscard]] Hit at(Cell c) const noexcept;

  private:
    friend struct Table;
    void room(int width, int height) noexcept;   // as it is drawn: the cell picked is brought into sight when it moved
    [[nodiscard]] int gutter() const noexcept;

    int top_ = 0, first_ = 0;   // the first row and the first column in sight
    int width_ = 80, height_ = 20;
};

struct Table : widget {
    WindowId                    window{};
    std::shared_ptr<TableState> state;
    bool                        selected = true;
    Interaction                 ix{};

    [[nodiscard]] Element view() const;

  private:
    [[nodiscard]] Element render(int w, int h) const;
};

} // namespace eemacs::tui
