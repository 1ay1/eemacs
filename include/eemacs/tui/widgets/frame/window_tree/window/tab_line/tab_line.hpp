#pragma once
// Frame › WindowTree › Window › TabLine
//
// tab-line-mode: the buffers shown in this window, as tabs. The current
// tab sits on the window's own background with an accent edge; the others
// recede into the bar. Every tab is `target::BufferTab`, its close button
// `target::BufferTabClose` (which only appears on the current or hovered
// tab, like modern editors).

#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct TabLine : widget {
    struct Tab {
        std::string name;
        bool        modified = false;
        std::string label{};   ///< what the tab reads when not its name ("*Terminal 2*" reads "Terminal 2")
    };

    WindowId         window{};
    std::vector<Tab> tabs;
    int              current = 0;
    bool             active = true;
    Interaction      ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
