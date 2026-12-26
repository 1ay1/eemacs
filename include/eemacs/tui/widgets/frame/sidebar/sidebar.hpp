#pragma once
// Frame › Sidebar
//
// The project panel in a terminal: a column of rows on the left, one per
// visible entry of the project tree. Indent, ▾/▸ for directories, a nerd-font
// icon, the name, and git state (M / A) or an unsaved ● at the right edge.
// The file in the selected window is lit; hover lights the row under the
// pointer, and the row whose right-click menu is open stays lit with it.
// A │ rule separates it from the windows.
//
// Targets: `SidebarRow{i}` (i = visible row), `SidebarFilter{}` (the header:
// a click starts filtering; with a filter, the filter line).

#include <optional>
#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct Sidebar : widget {
    struct Row {
        int         depth = 0;
        std::string name;
        bool        dir = false;
        bool        open = false;
        char        git = 0;          // 'M' / 'A' / 0
        bool        modified = false; // unsaved
        bool        current = false;  // shown in the selected window
        bool        marked = false;   // its right-click menu is open: stays lit
        std::vector<int> matches;     // matched name bytes while filtering (lit in the match face)
    };

    /// Filtering: a search line under the header ("⌕ tac▏   2 files").
    struct Filter {
        std::string query;
        std::string count;            // "2 files"
        bool        typing = true;    // keys go to the filter (cursor shown)
    };

    std::string                title;    // "EEMACS"
    std::optional<std::string> branch;   // "main"
    std::vector<Row>           rows;
    std::optional<Filter>      filter;
    std::optional<int>         cursor;   // keyboard row while filtering (lit like hover)
    int                        top = 0;  // first row shown (scroll)
    int                        width = 28;
    Interaction                ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
