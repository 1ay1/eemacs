#pragma once
// eemacs::core — what right-clicking a row of the project panel offers.
//
// One list for every frontend: a header naming the row, then the actions
// that make sense for a folder or a file. Emacs Mode shows the dired /
// treemacs key beside each action (the menu teaches the keyboard instead of
// hiding it); the beginner setup hides keys. Each frontend turns the plain
// rows into its own menu widget and runs the TreeAction it gets back.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

/// Where the sample project lives, for absolute paths ("Copy Path").
inline constexpr std::string_view kProjectRoot = "~/projects/eemacs";

enum class TreeAction : std::uint8_t {
    open, open_side, toggle, collapse_all, new_file, new_folder, copy_path, copy_relative, reveal, rename, remove,
    find_in, terminal, cut, copy, paste, duplicate, upload, download,
};

struct TreeMenuRow {
    enum class Kind : std::uint8_t { header, item, separator };
    Kind                      kind = Kind::item;
    std::string               label;    // "Open to the Side"
    std::string               keys;     // "o" (empty in the beginner setup)
    std::optional<TreeAction> action;   // set on items
};

struct TreeMenuFor {
    std::string_view name;            // the row's file or folder name
    bool             dir = false;
    bool             open = false;    // a folder that is expanded
    bool             emacs = false;   // Emacs Mode: show keys
    bool             mac = false;     // "Reveal in Finder"
    bool             live = false;    // the file system is there: find in it, a terminal, cut and paste
    bool             root = false;    // the project's own folder (a click beside the rows)
    bool             can_paste = false;   // a file was cut or copied
    bool             away = false;    // it is on a server
};

[[nodiscard]] std::vector<TreeMenuRow> tree_menu(const TreeMenuFor& f);

/// What the echo area says for an action the frontend doesn't perform
/// itself (copying a path, and the file-system actions a preview can't do
/// yet); nullopt for open / open_side / toggle / collapse_all.
/// `path` is relative to the project root.
struct TreeEcho {
    std::string text;
    bool        success = false;   // a "done" message rather than a hint
};
[[nodiscard]] std::optional<TreeEcho> tree_echo(TreeAction a, std::string_view path, bool beginner, bool mac);

} // namespace eemacs::core
