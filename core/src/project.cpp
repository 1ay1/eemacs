// eemacs::core — the project tree.

#include <eemacs/core/project.hpp>

#include <array>

namespace eemacs::core {

std::span<const TreeNode> sample_project() noexcept {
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

std::vector<int> visible_rows(std::span<const TreeNode> tree, const std::vector<bool>& open) {
    std::vector<int> out;
    int hide_below = -1;   // depth of the closed directory whose children are being skipped
    for (int i = 0; i < static_cast<int>(tree.size()); ++i) {
        const auto k = static_cast<std::size_t>(i);
        const TreeNode& n = tree[k];
        if (hide_below >= 0 && n.depth > hide_below) continue;
        hide_below = -1;
        out.push_back(i);
        const bool is_open = k < open.size() ? open[k] : n.open;
        if (n.dir && !is_open) hide_below = n.depth;
    }
    return out;
}

std::string path_of(std::span<const TreeNode> tree, std::size_t i) {
    std::vector<std::string_view> path;
    for (std::size_t k = 0; k <= i && k < tree.size(); ++k) {
        path.resize(static_cast<std::size_t>(tree[k].depth));
        path.push_back(tree[k].name);
    }
    std::string out;
    for (const auto p : path) out += (out.empty() ? "" : "/") + std::string(p);
    return out;
}

std::vector<ProjectFile> files_of(std::span<const TreeNode> tree) {
    std::vector<ProjectFile> out;
    std::vector<std::string_view> path;   // directories above the current node
    for (const TreeNode& n : tree) {
        path.resize(static_cast<std::size_t>(n.depth));
        if (n.dir) { path.push_back(n.name); continue; }
        std::string dir;
        for (const auto p : path) dir += (dir.empty() ? "" : "/") + std::string(p);
        out.push_back({std::move(dir), std::string(n.name)});
    }
    return out;
}

std::vector<bool> initial_open(std::span<const TreeNode> tree) {
    std::vector<bool> out;
    for (const auto& n : tree) out.push_back(n.open);
    return out;
}

} // namespace eemacs::core
