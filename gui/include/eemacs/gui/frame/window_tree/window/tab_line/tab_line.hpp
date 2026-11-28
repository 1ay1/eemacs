#pragma once
// Frame › WindowTree › Window › TabLine
//
// tab-line-mode: the buffers shown in this window, Zed/VS Code style. The
// current tab merges into the window (window background, accent edge on
// top); the others recede into the bar. A modified tab shows a dot that
// turns into × under the pointer. Targets: `BufferTab`, `BufferTabClose`
// (middle-click a tab to close it is the program's call). Tabs that don't
// fit the window fold into a "+N" chip, keeping the current tab and as many
// of its neighbours as fit, like a browser's tab strip.

#include <string>
#include <vector>

#include "../../../../core/look.hpp"
#include "../../../../core/widget.hpp"

namespace eemacs::gui {

struct TabLine {
    struct Tab {
        std::string name;
        bool        modified = false;
    };

    WindowId         window{};
    Look             look{};
    std::vector<Tab> tabs;
    int              current = 0;
    bool             active = true;
    float            avail = 1e9f;   // window width: tabs that don't fit fold into "+N"

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
