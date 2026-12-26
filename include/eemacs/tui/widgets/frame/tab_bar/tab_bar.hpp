#pragma once
// Frame › TabBar
//
// tab-bar-mode: frame-level tabs (window configurations). Numbered tabs
// (tab-bar-tab-hints), a close button per tab, and a "+" to open one.
// Targets: `Tab{i}`, `TabClose{i}`, `TabNew{}`; middle-click a tab to
// close it is the program's call.

#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct TabBar : widget {
    std::vector<std::string> tabs;
    int                      current = 0;
    Interaction              ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
