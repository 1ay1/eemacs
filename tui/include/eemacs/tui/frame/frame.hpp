#pragma once
// Frame — the root widget.
//
//     Frame
//     ├── MenuBar?
//     ├── TabBar?
//     ├── WindowTree ── Split* ── Window ── TabLine? · HeaderLine? · TextArea · ModeLine
//     │                                                            └ Gutter · text · ScrollBar
//     ├── EchoArea ── Minibuffer · Completions?
//     └── [Layer]  ── Menu | CompletionPopup | WhichKey | Transient | Tooltip | Chooser | Palette   (floating)
//
// The Frame is where the Interaction enters the tree (every child gets the
// same hover/held state), and where popups are placed: anchors are
// resolved against last frame's painted rects in view(), then the layers
// float over the base with maya's clamp-and-flip placement.

#include <optional>
#include <vector>

#include "../core/widget.hpp"
#include "../input/interaction.hpp"
#include "echo_area/echo_area.hpp"
#include "menu_bar/menu_bar.hpp"
#include "popup/popup.hpp"
#include "sidebar/sidebar.hpp"
#include "tab_bar/tab_bar.hpp"
#include "window_tree/window_tree.hpp"

namespace eemacs::tui {

struct Frame : widget {
    std::optional<MenuBar> menu_bar;
    std::optional<TabBar>  tab_bar;
    std::optional<Sidebar> sidebar;   // project panel (hidden below 100 columns)
    WindowTree             windows{};
    EchoArea               echo{};
    std::vector<Layer>     layers;
    Interaction            ix{};

    [[nodiscard]] Element view() const;

    /// Screen cell of a window's cursor, from last frame's layout.
    [[nodiscard]] static std::optional<Cell> point_cell(const WindowTree& t, WindowId w);

private:
    struct Placed {
        Popup        popup;
        Cell         cell;
        anchor::Side side;
        bool         bottom_edge;
        bool         centered = false;
        bool         top_centre = false;   // cell.y is the row
    };
    [[nodiscard]] Element render(int w, int h, const std::vector<Placed>& placed) const;
};

} // namespace eemacs::tui
