#pragma once
// Frame › Sidebar › TreeRow
//
// One row of the project tree: a folder (an arrow and a folder that opens)
// or a file (its type's icon), stepped in by its depth. Its colour says its
// git state, a letter at the right names it, and a dot marks unsaved text.
// Icons, git colours and the indent are the look's (Settings › Window ›
// Project panel). `SidebarRow{index}`.

#include <cstdint>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct TreeRow {
    struct Row {
        int         depth = 0;
        std::string name;
        bool        dir = false;
        bool        open = false;      // directories: expanded
        char        git = 0;           // 'M' modified, 'A' added, 0 clean
        bool        ignored = false;   // .gitignore names it: drawn quieter
        bool        modified = false;  // unsaved changes
        bool        current = false;   // the selected window shows it
        bool        marked = false;    // its context menu is open
        std::vector<int> matches;      // matched name code points while filtering
    };

    Look          look{};
    std::uint16_t index = 0;
    Row           row{};
    bool          lit = false;   ///< the keyboard is on it (while filtering)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
