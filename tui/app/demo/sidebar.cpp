// demo — the project panel in the terminal: rows from core's project tree,
// what's open, what a click does.

#include "demo/reduce.hpp"

namespace demo {

Sidebar sidebar_of(const Model& m) {
    const auto tree = eemacs::core::sample_project();
    const Window* sel = find_window(m.tree.root, m.selected);
    Sidebar s{.title = "EEMACS", .branch = std::string("main"), .top = m.sidebar_top};
    for (const int i : visible_tree(m)) {
        const auto k = static_cast<std::size_t>(i);
        const auto& n = tree[k];
        const Buffer* b = n.dir ? nullptr : buffer_named(m, n.name);
        s.rows.push_back({
            .depth = n.depth,
            .name = std::string(n.name),
            .dir = n.dir,
            .open = n.dir && k < m.tree_open.size() && m.tree_open[k],
            .git = n.git,
            .modified = b && b->info.modified,
            .current = !n.dir && sel && sel->buffer.name == n.name,
        });
    }
    return s;
}

void activate_tree(Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const auto& n = eemacs::core::sample_project()[i];
    if (n.dir) {
        if (i < m.tree_open.size()) m.tree_open[i] = !m.tree_open[i];
        return;
    }
    Window* w = selected_window(m);
    if (const Buffer* b = buffer_named(m, n.name); b && w) {
        show(m, *w, *b);
        return;
    }
    message(m, beginner(m) ? "This preview only has a few files \u2014 try text_area.cpp or README.md"
                           : "find-file: " + std::string(n.name) + " (UI demo: not loaded)",
            echo::Severity::hint);
}

} // namespace demo
