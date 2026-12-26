// eemacs::core — the project tree.

#include <eemacs/core/project.hpp>

#include <algorithm>
#include <array>

#include <eemacs/core/fuzzy.hpp>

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
    if (i >= tree.size()) return {};
    std::string out(tree[i].name);
    // back up to each folder above: the panel asks this for every row it draws
    for (int depth = tree[i].depth; depth > 0 && i > 0;)
        if (tree[--i].depth == depth - 1) {
            out = std::string(tree[i].name) + "/" + out;
            --depth;
        }
    return out;
}

std::vector<ProjectFile> files_of(std::span<const TreeNode> tree) {
    std::vector<ProjectFile> out;
    std::vector<std::string_view> path;   // directories above the current node
    for (const TreeNode& n : tree) {
        path.resize(static_cast<std::size_t>(n.depth));
        if (n.dir) { path.push_back(n.name); continue; }
        if (n.ignored) continue;   // a build's output isn't what anyone opens by name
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

std::vector<FileMatch> search_files(std::span<const TreeNode> tree, std::string_view query,
                                    bool (*is_open)(std::string_view, const void*), const void* ctx) {
    std::vector<FileMatch> hits;
    for (auto& f : files_of(tree)) {
        const std::string full = f.dir.empty() ? f.name : f.dir + "/" + f.name;
        const auto on_name = fuzzy(f.name, query);
        const auto on_path = fuzzy(full, query);
        if (!on_name && !on_path) continue;
        // a match only through scattered letters of the folder path is noise
        if (!on_name && on_path->score < 25 * static_cast<int>(on_path->matches.size())) continue;
        int score = std::max(on_name ? on_name->score + 12 : -1000, on_path ? on_path->score : -1000);
        if (is_open && is_open(f.name, ctx)) score += 3;
        std::vector<int> marks = on_name ? on_name->matches : std::vector<int>{};
        hits.push_back({std::move(f), score, std::move(marks)});
    }
    std::ranges::stable_sort(hits, [](const FileMatch& a, const FileMatch& b) { return a.score > b.score; });
    return hits;
}

TreeFilter filter_tree(std::span<const TreeNode> tree, std::string_view query) {
    TreeFilter out;
    if (query.empty()) return out;
    // "src/tac": the part before the last '/' matches the folders, the rest the name
    const auto slash = query.rfind('/');
    const std::string_view dirq = slash == std::string_view::npos ? std::string_view{} : query.substr(0, slash);
    const std::string_view nameq = slash == std::string_view::npos ? query : query.substr(slash + 1);
    std::vector<int> above;   // the folders on the path to the current node
    std::vector<bool> shown(tree.size(), false);
    std::vector<std::vector<int>> marks(tree.size());
    int best_node = -1, best_score = 0;
    for (int i = 0; i < static_cast<int>(tree.size()); ++i) {
        const TreeNode& n = tree[static_cast<std::size_t>(i)];
        above.resize(static_cast<std::size_t>(n.depth));
        if (n.dir) { above.push_back(i); continue; }
        std::optional<FuzzyMatch> name_m = nameq.empty() ? std::optional<FuzzyMatch>(FuzzyMatch{}) : fuzzy(n.name, nameq);
        if (!name_m) continue;
        int score = name_m->score;
        if (!dirq.empty()) {
            // the folder path "gui/src/text_area", and where each folder's name starts in it
            std::string path;
            std::vector<std::size_t> starts;
            for (const int d : above) {
                if (!path.empty()) path += '/';
                starts.push_back(path.size());
                path += tree[static_cast<std::size_t>(d)].name;
            }
            const auto dir_m = fuzzy(path, dirq);
            if (!dir_m) continue;
            score += dir_m->score;
            // light the matched letters on the folder rows (the first file to show a folder wins)
            for (std::size_t k = 0; k < above.size(); ++k) {
                auto& fm = marks[static_cast<std::size_t>(above[k])];
                if (!fm.empty()) continue;
                const std::size_t from = starts[k], to = from + tree[static_cast<std::size_t>(above[k])].name.size();
                for (const int b : dir_m->matches)
                    if (static_cast<std::size_t>(b) >= from && static_cast<std::size_t>(b) < to)
                        fm.push_back(b - static_cast<int>(from));
            }
        }
        ++out.files;
        shown[static_cast<std::size_t>(i)] = true;
        marks[static_cast<std::size_t>(i)] = name_m->matches;
        for (const int d : above) shown[static_cast<std::size_t>(d)] = true;
        if (best_node < 0 || score > best_score) { best_node = i; best_score = score; }
    }
    for (int i = 0; i < static_cast<int>(tree.size()); ++i) {
        if (!shown[static_cast<std::size_t>(i)]) continue;
        if (i == best_node) out.best = out.rows.size();
        out.rows.push_back(i);
        out.matches.push_back(std::move(marks[static_cast<std::size_t>(i)]));
    }
    return out;
}

std::string filter_count(int files, bool beginner) {
    if (files <= 0) return beginner ? "No matching files" : "No files";
    return std::to_string(files) + (files == 1 ? " file" : " files");
}

} // namespace eemacs::core
