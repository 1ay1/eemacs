#include <eemacs/core/tree_menu.hpp>

namespace eemacs::core {

std::vector<TreeMenuRow> tree_menu(const TreeMenuFor& f) {
    using K = TreeMenuRow::Kind;
    std::vector<TreeMenuRow> out;
    const auto item = [&](std::string_view label, std::string_view key, TreeAction a) {
        out.push_back({K::item, std::string(label), f.emacs ? std::string(key) : std::string(), a});
    };
    const auto sep = [&] { out.push_back({K::separator, {}, {}, std::nullopt}); };
    const std::string_view reveal = f.mac ? "Reveal in Finder" : "Reveal in File Manager";

    out.push_back({K::header, std::string(f.name), {}, std::nullopt});
    if (f.dir) {
        item("New File\u2026", "C-x C-f", TreeAction::new_file);
        item("New Folder\u2026", "+", TreeAction::new_folder);
        sep();
        item(f.open ? "Collapse" : "Expand", "TAB", TreeAction::toggle);
        item("Collapse All", "C-c C-w", TreeAction::collapse_all);
        sep();
        item("Copy Path", "w", TreeAction::copy_path);
        item(reveal, "", TreeAction::reveal);
    } else {
        item("Open", "RET", TreeAction::open);
        item("Open to the Side", "o", TreeAction::open_side);
        sep();
        item("Copy Path", "w", TreeAction::copy_path);
        item("Copy Relative Path", "", TreeAction::copy_relative);
        item(reveal, "", TreeAction::reveal);
    }
    sep();
    item("Rename\u2026", "R", TreeAction::rename);
    item("Delete", "D", TreeAction::remove);
    return out;
}

std::optional<TreeEcho> tree_echo(TreeAction a, std::string_view path, bool beginner, bool mac) {
    const std::string p(path);
    const auto preview = [&](std::string_view what, std::string_view lisp) -> TreeEcho {
        return {beginner ? std::string(what) + " isn't available in this preview yet"
                         : std::string(lisp) + ": " + p + " (UI demo: no file system yet)",
                false};
    };
    switch (a) {
    case TreeAction::open:
    case TreeAction::open_side:
    case TreeAction::toggle:
    case TreeAction::collapse_all: return std::nullopt;
    case TreeAction::copy_path:
        return TreeEcho{(beginner ? "Copied " : "Copied to kill ring: ") + std::string("~/projects/eemacs/") + p, true};
    case TreeAction::copy_relative: return TreeEcho{"Copied " + p, true};
    case TreeAction::reveal: return preview(mac ? "Reveal in Finder" : "Reveal", "reveal-in-folder");
    case TreeAction::new_file: return preview("New File", "find-file");
    case TreeAction::new_folder: return preview("New Folder", "make-directory");
    case TreeAction::rename: return preview("Rename", "rename-file");
    case TreeAction::remove: return preview("Delete", "delete-file");
    }
    return std::nullopt;
}

} // namespace eemacs::core
