// demo — the project panel: a sample project, what's open, what a click does.

#include "demo/reduce.hpp"


namespace demo {

Sidebar sidebar_of(const Model& m) {
    const auto tree = project_tree();
    const Window* sel = find_window(m.tree, m.selected);
    Sidebar s{.title = "EEMACS", .branch = std::string("main"), .scroll = m.sidebar_scroll};
    const auto* menu_for = std::get_if<overlay::TreeMenu>(&m.overlay);
    for (const int i : visible_tree(m)) {
        const TreeNode& n = tree[static_cast<std::size_t>(i)];
        const Buffer* b = n.dir ? nullptr : buffer_named(m, n.name);
        const bool marked = menu_for && menu_for->row == static_cast<int>(s.rows.size());
        s.rows.push_back({
            .depth = n.depth,
            .name = std::string(n.name),
            .dir = n.dir,
            .open = n.dir && m.tree_open[static_cast<std::size_t>(i)],
            .git = n.git,
            .modified = b && b->info.modified,
            .current = !n.dir && sel && sel->buffer.name == n.name,
            .marked = marked,
        });
    }
    return s;
}

void activate_tree(Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    if (n.dir) {
        m.tree_open[i] = !m.tree_open[i];
        return;
    }
    Window* w = selected_window(m);
    if (const Buffer* b = buffer_named(m, n.name); b && w) {
        const bool was_page = is_page(w->buffer.name);
        show(*w, *b);
        if (was_page) w->display = Display{};   // code gets the code look back
        return;
    }
    message(m, beginner(m) ? "This preview only has a few files \u2014 try text_area.cpp or README.md"
                           : "find-file: " + std::string(n.name) + " (UI demo: not loaded)",
            echo::Severity::hint);
}

// ── right-click on a row ────────────────────────────────────────────────────────────

namespace {

enum class TreeAction : std::uint8_t {
    open, open_side, toggle, collapse_all, new_file, new_folder, copy_path, copy_relative, reveal, rename, remove,
};
struct TreeItem {
    menu::Entry               entry;
    std::optional<TreeAction> action;
};

[[nodiscard]] std::vector<TreeItem> tree_items(const Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return {};
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    // Emacs Mode shows the dired / treemacs key for each action: the menu
    // teaches the keyboard instead of hiding it.
    const bool emacs = !beginner(m);
    const auto item = [&](std::string_view label, std::string_view key, TreeAction a) -> TreeItem {
        return {menu::Item{std::string(label), emacs ? std::string(key) : std::string(), true, menu::Check::none, false}, a};
    };
    const TreeItem sep{menu::Separator{}, std::nullopt};
    const std::string_view reveal = m.keymap == mayag::Keymap::mac ? "Reveal in Finder" : "Reveal in File Manager";
    std::vector<TreeItem> out;
    out.push_back({menu::Header{std::string(n.name)}, std::nullopt});
    if (n.dir) {
        const bool open = m.tree_open[i];
        out.push_back(item("New File\u2026", "C-x C-f", TreeAction::new_file));
        out.push_back(item("New Folder\u2026", "+", TreeAction::new_folder));
        out.push_back(sep);
        out.push_back(item(open ? "Collapse" : "Expand", "TAB", TreeAction::toggle));
        out.push_back(item("Collapse All", "C-c C-w", TreeAction::collapse_all));
        out.push_back(sep);
        out.push_back(item("Copy Path", "w", TreeAction::copy_path));
        out.push_back(item(reveal, "", TreeAction::reveal));
    } else {
        out.push_back(item("Open", "RET", TreeAction::open));
        out.push_back(item("Open to the Side", "o", TreeAction::open_side));
        out.push_back(sep);
        out.push_back(item("Copy Path", "w", TreeAction::copy_path));
        out.push_back(item("Copy Relative Path", "", TreeAction::copy_relative));
        out.push_back(item(reveal, "", TreeAction::reveal));
    }
    out.push_back(sep);
    out.push_back(item("Rename\u2026", "R", TreeAction::rename));
    out.push_back(item("Delete", "D", TreeAction::remove));
    return out;
}

} // namespace

std::vector<menu::Entry> tree_menu_entries(const Model& m, int row) {
    std::vector<menu::Entry> out;
    for (auto& it : tree_items(m, row)) out.push_back(std::move(it.entry));
    return out;
}

Cmd activate_tree_menu(Model& m, int row, int item) {
    const auto items = tree_items(m, row);
    m.overlay = overlay::None{};
    if (item < 0 || item >= static_cast<int>(items.size())) return {};
    const auto action = items[static_cast<std::size_t>(item)].action;
    if (!action) return {};
    const auto i = static_cast<std::size_t>(visible_tree(m)[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    const std::string path = eemacs::core::path_of(project_tree(), i);
    const bool easy = beginner(m);
    const auto preview = [&](std::string_view what, std::string_view lisp) {
        message(m, easy ? std::string(what) + " isn't available in this preview yet"
                        : std::string(lisp) + ": " + path + " (UI demo: no file system yet)",
                echo::Severity::hint);
    };
    switch (*action) {
    case TreeAction::open: activate_tree(m, row); break;
    case TreeAction::open_side: {
        const Buffer* b = buffer_named(m, n.name);
        if (!b) { activate_tree(m, row); break; }   // says it isn't loaded
        Cmd c = run(m, Command::split_right);
        if (Window* w = selected_window(m)) { show(*w, *b); w->display = Display{}; }
        return c;
    }
    case TreeAction::toggle: m.tree_open[i] = !m.tree_open[i]; break;
    case TreeAction::collapse_all: std::ranges::fill(m.tree_open, false); break;
    case TreeAction::copy_path:
        message(m, (easy ? "Copied " : "Copied to kill ring: ") + std::string("~/projects/eemacs/") + path,
                echo::Severity::success);
        break;
    case TreeAction::copy_relative: message(m, "Copied " + path, echo::Severity::success); break;
    case TreeAction::reveal: preview(m.keymap == mayag::Keymap::mac ? "Reveal in Finder" : "Reveal", "reveal-in-folder"); break;
    case TreeAction::new_file: preview("New File", "find-file"); break;
    case TreeAction::new_folder: preview("New Folder", "make-directory"); break;
    case TreeAction::rename: preview("Rename", "rename-file"); break;
    case TreeAction::remove: preview("Delete", "delete-file"); break;
    }
    return {};
}

} // namespace demo
