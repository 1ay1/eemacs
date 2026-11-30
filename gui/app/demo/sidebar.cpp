// demo — the project panel: a sample project, what's open, what a click does.

#include "demo/reduce.hpp"

#include <eemacs/core/clipboard.hpp>
#include <eemacs/core/tree_menu.hpp>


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

using eemacs::core::TreeAction;
using eemacs::core::TreeMenuRow;

/// core's rows for `row` (empty when it isn't a row).
[[nodiscard]] std::vector<TreeMenuRow> tree_items(const Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return {};
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    return eemacs::core::tree_menu({.name = n.name,
                                    .dir = n.dir,
                                    .open = n.dir && m.tree_open[i],
                                    .emacs = !beginner(m),
                                    .mac = m.keymap == mayag::Keymap::mac});
}

} // namespace

std::vector<menu::Entry> tree_menu_entries(const Model& m, int row) {
    std::vector<menu::Entry> out;
    for (auto& r : tree_items(m, row)) {
        switch (r.kind) {
        case TreeMenuRow::Kind::header: out.push_back(menu::Header{std::move(r.label)}); break;
        case TreeMenuRow::Kind::separator: out.push_back(menu::Separator{}); break;
        case TreeMenuRow::Kind::item:
            out.push_back(menu::Item{std::move(r.label), std::move(r.keys), true, menu::Check::none, false});
            break;
        }
    }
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
    // copying a path and the file-system actions only say something
    const std::string path = eemacs::core::path_of(project_tree(), i);
    if (auto e = eemacs::core::tree_echo(*action, path, beginner(m), m.keymap == mayag::Keymap::mac)) {
        message(m, std::move(e->text), e->success ? echo::Severity::success : echo::Severity::hint);
        if (auto clip = eemacs::core::tree_clipboard(*action, path)) return mayag::WriteClipboard{std::move(*clip)};
        return {};
    }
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
    default: break;
    }
    return {};
}

} // namespace demo
