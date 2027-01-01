#pragma once
// Frame › WindowTree › Window › TabLine
//
// tab-line-mode: the buffers shown in this window, Zed/VS Code style.
//
//     TabLine
//     ├── IconButton*   back · forward            (a pane of files)
//     ├── FileTab*      a tab each; "+N" for those that don't fit
//     └── IconButton*   Preview (or Text, in one) · new file · split   |   new terminal (the panel)
//
// Targets: `BufferTab`, `BufferTabClose`, `PaneAct{window, what}`
// (middle-click a tab to close it is the program's call). Tabs that don't
// fit the window fold into a "+N" chip, keeping the current tab and as many
// of its neighbours as fit, like a browser's tab strip.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/tab_line/file_tab/file_tab.hpp>

namespace eemacs::gui {

struct TabLine {
    using Tab = FileTab::Tab;

    WindowId         window{};
    Look             look{};
    std::vector<Tab> tabs;
    /// Zed's buttons: back and forward before the tabs, new and split after
    /// (nullopt: none).
    struct Buttons {
        bool back = false, forward = false;
        bool terminal = false;   ///< only "new terminal"
        eemacs::core::BufferView::Offer preview{};   ///< the file can be shown as what it is
    };
    std::optional<Buttons> buttons;
    int              current = 0;
    int              lifted = -1;    ///< the tab being dragged elsewhere (-1: none)
    bool             active = true;
    float            avail = 1e9f;   // window width: tabs that don't fit fold into "+N"

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
