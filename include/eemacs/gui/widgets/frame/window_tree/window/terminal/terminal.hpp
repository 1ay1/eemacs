#pragma once
// Window › Terminal
//
// A program's terminal, drawn as one: cells on an exact grid, each edge on a
// device pixel, a row rebuilt only when its cells changed (mayag's terminal
// view). The grid is the app's (its emulator fills it); this widget is told
// the colours and the pane's size, and says how many cells fit.
//
// Mouse: presses and drags come with `Terminal::node(window)`, the wheel
// with `target::TextArea{window}`.

#include <cstdint>
#include <memory>

#include <mayag/mayag.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

namespace mayag::dsl {
struct TermGrid;
}

namespace eemacs::gui {

struct Terminal {
    /// Where the cells are, as last drawn: for turning a pointer into a cell.
    struct Cells {
        float cell_w = 8.0f, cell_h = 18.0f, x = 8.0f, y = 6.0f;
    };

    WindowId                    window{};
    Look                        look{};
    bool                        selected = false;
    const mayag::dsl::TermGrid* grid = nullptr;   ///< outlives the frame
    std::uint32_t               fg = 0xC0CAF5, bg = 0x1A1B26, cursor = 0xC0CAF5, selection = 0x33467C;   ///< 0xRRGGBB
    std::uint32_t               match = 0x3D59A1, match_current = 0xE0AF68;   ///< what a search found, and the one it is at
    std::shared_ptr<mayag::ScrollState> scroll;   ///< the window's: layout measures the pane into it
    std::shared_ptr<Viewport::CaretClock> clock;  ///< the window's: when the cursor last moved (its blink)
    int                         history = 0, offset = 0;   ///< rows scrolled away, and how far up the view is
    std::uint64_t               font_key = 0;     ///< changes when the code font does
    float                       text_delta = 0;   ///< its text beside the code's size (Settings › Terminal › Text size)
    Cells*                      cells = nullptr;  ///< written by view()
    /// Called by view() when the pane holds another number of cells than the grid has.
    void (*fitted)(WindowId, int cols, int rows) = nullptr;

    [[nodiscard]] static std::uint64_t node(WindowId w) noexcept;
    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
