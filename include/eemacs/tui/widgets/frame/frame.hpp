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

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/widgets/frame/echo_area/echo_area.hpp>
#include <eemacs/tui/widgets/frame/menu_bar/menu_bar.hpp>
#include <eemacs/tui/widgets/frame/popup/popup.hpp>
#include <eemacs/tui/widgets/frame/sidebar/sidebar.hpp>
#include <eemacs/tui/widgets/frame/tab_bar/tab_bar.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window_tree.hpp>

namespace eemacs::tui {

/// A Lisp child frame (corfu, posframe, vertico-posframe, transient): a
/// bordered box floating at a cell of its anchor window's text, showing a
/// bare window or the minibuffer's lines.
struct ChildFrame {
    WindowId                 anchor{};
    int                      dx = 0, dy = 0;     // cells from the anchor's text origin
    int                      width = 0, height = 0;
    std::optional<Window>    window;
    std::optional<echo::Lines> lines;
};

struct Frame : widget {
    std::optional<MenuBar> menu_bar;
    std::optional<TabBar>  tab_bar;
    std::optional<Sidebar> sidebar;   // project panel (hidden below 100 columns)
    WindowTree             windows{};
    EchoArea               echo{};
    std::vector<Layer>     layers;
    std::vector<ChildFrame> child_frames;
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
    struct PlacedChild {
        ChildFrame frame;
        Cell       cell;
    };
    [[nodiscard]] Element render(int w, int h, const std::vector<Placed>& placed,
                                 const std::vector<PlacedChild>& children) const;
};

} // namespace eemacs::tui
