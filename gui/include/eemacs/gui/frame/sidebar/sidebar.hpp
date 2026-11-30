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
// Targets: `SidebarRow{i}` (i = visible row).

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
    };

    Look                                look{};
    std::string                         title;    // "EEMACS"
    std::optional<std::string>          branch;   // "main"
    std::vector<Row>                    rows;
    std::shared_ptr<mayag::ScrollState> scroll;

    static constexpr float kWidth = 224;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
