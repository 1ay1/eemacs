#pragma once
// Frame › Sidebar
//
// The project panel: a file tree on the left, the way Zed and VS Code show a
// project. A header (project name, git branch), then one row per visible
// entry: indent, chevron + folder for directories, a file icon for files,
// the name, and its git state (M / A) and unsaved dot on the right. The
// file shown in the selected window is lit. It scrolls on its own.
//
// In Emacs terms it is treemacs / dired-sidebar; the Frame hides it when the
// window is too narrow to spare the width.
//
// Targets: `SidebarRow{i}` (i = visible row), `SidebarFilter{}` (the header's
// search button, and the filter line while filtering).

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <mayag/mayag.hpp>

#include "../../core/look.hpp"
#include "../../core/widget.hpp"

namespace eemacs::gui {

struct Sidebar {
    struct Row {
        int         depth = 0;
        std::string name;
        bool        dir = false;
        bool        open = false;      // directories: expanded
        char        git = 0;           // 'M' modified, 'A' added, 0 clean
        bool        modified = false;  // unsaved changes
        bool        current = false;   // the selected window shows it
        bool        marked = false;    // its context menu is open
        std::vector<int> matches;      // matched name code points while filtering
    };
    /// Filtering: a search line under the header.
    struct Filter {
        std::string query;
        std::string count;             // "2 files"
        bool        typing = true;     // keys go to it (cursor shown)
    };

    Look                                look{};
    std::string                         title;    // "EEMACS"
    std::optional<std::string>          branch;   // "main"
    std::vector<Row>                    rows;
    std::optional<Filter>               filter;
    std::optional<int>                  cursor;   // keyboard row while filtering
    std::shared_ptr<mayag::ScrollState> scroll;

    static constexpr float kWidth = 224;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
