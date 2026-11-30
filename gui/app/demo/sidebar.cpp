// demo — the project panel: a sample project, what's open, what a click does.

#include "demo/commands.hpp"

#include <array>

namespace demo {

std::span<const TreeNode> project_tree() noexcept {
    static constexpr auto tree = std::to_array<TreeNode>({
        {0, "core", true, 0, false},
        {1, "include", true, 0, false},
        {2, "commands.hpp", false, 0, false},
        {1, "src", true, 0, false},
        {2, "commands.cpp", false, 0, false},
        {0, "gui", true, 'M', true},
        {1, "app", true, 0, false},
        {2, "main.cpp", false, 0, false},
        {2, "snap.cpp", false, 0, false},
        {1, "include", true, 0, false},
        {2, "gui.hpp", false, 0, false},
        {1, "src", true, 'M', true},
        {2, "face", true, 0, false},
        {3, "themes.cpp", false, 0, false},
        {2, "frame", true, 0, false},
        {3, "frame.cpp", false, 0, false},
        {3, "page.cpp", false, 'A', false},
        {2, "text_area", true, 'M', true},
        {3, "gutter.cpp", false, 0, false},
        {3, "scroll_bar.cpp", false, 'A', false},
        {3, "text_area.cpp", false, 'M', false},
        {1, "CMakeLists.txt", false, 0, false},
        {0, "tui", true, 0, false},
        {1, "app", true, 0, false},
        {2, "main.cpp", false, 0, false},
        {1, "src", true, 0, false},
        {2, "frame.cpp", false, 0, false},
        {0, ".gitmodules", false, 0, false},
        {0, "README.md", false, 0, false},
    });
    return tree;
}

std::vector<ProjectFile> project_files() {
    std::vector<ProjectFile> out;
    std::vector<std::string_view> path;   // directories above the current node
    for (const TreeNode& n : project_tree()) {
        path.resize(static_cast<std::size_t>(n.depth));
        if (n.dir) { path.push_back(n.name); continue; }
        std::string dir;
        for (const auto p : path) dir += (dir.empty() ? "" : "/") + std::string(p);
        out.push_back({std::move(dir), std::string(n.name)});
    }
    return out;
}

std::vector<int> visible_tree(const Model& m) {
    const auto tree = project_tree();
    std::vector<int> out;
    int hide_below = -1;   // depth of the closed directory whose children are being skipped
    for (int i = 0; i < static_cast<int>(tree.size()); ++i) {
        const TreeNode& n = tree[static_cast<std::size_t>(i)];
        if (hide_below >= 0 && n.depth > hide_below) continue;
        hide_below = -1;
        out.push_back(i);
        const bool open = static_cast<std::size_t>(i) < m.tree_open.size() ? m.tree_open[static_cast<std::size_t>(i)]
                                                                          : n.open;
        if (n.dir && !open) hide_below = n.depth;
    }
    return out;
}

Sidebar sidebar_of(const Model& m) {
    const auto tree = project_tree();
    const Window* sel = find_window(m.tree, m.selected);
    Sidebar s{.title = "EEMACS", .branch = std::string("main"), .scroll = m.sidebar_scroll};
    for (const int i : visible_tree(m)) {
        const TreeNode& n = tree[static_cast<std::size_t>(i)];
        const Buffer* b = n.dir ? nullptr : buffer_named(m, n.name);
        s.rows.push_back({
            .depth = n.depth,
            .name = std::string(n.name),
            .dir = n.dir,
            .open = n.dir && m.tree_open[static_cast<std::size_t>(i)],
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

} // namespace demo
