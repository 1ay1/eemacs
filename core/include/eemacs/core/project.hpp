#pragma once
// eemacs::core — the project tree, as both frontends' project panels and
// Quick Open see it. Depth-first: a directory's children follow it with
// depth + 1. Until a real file system is wired in, `sample_project()` is the
// demo's project (the eemacs repo itself).

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

struct TreeNode {
    int              depth;
    std::string_view name;
    bool             dir;
    char             git;    // 'M' modified, 'A' added, 0 clean
    bool             open;   // directories: expanded at start
};

[[nodiscard]] std::span<const TreeNode> sample_project() noexcept;

/// Indices of the rows on screen: a closed directory hides its children.
/// `open[i]` overrides node i's starting state (missing entries use it).
[[nodiscard]] std::vector<int> visible_rows(std::span<const TreeNode> tree, const std::vector<bool>& open);

/// "gui/src/text_area/text_area.cpp": node i's path from the project root.
[[nodiscard]] std::string path_of(std::span<const TreeNode> tree, std::size_t i);

/// Every file as {folder path, name}, for Quick Open.
struct ProjectFile { std::string dir; std::string name; };
[[nodiscard]] std::vector<ProjectFile> files_of(std::span<const TreeNode> tree);

/// Each node's starting open state (the initial `open` vector).
[[nodiscard]] std::vector<bool> initial_open(std::span<const TreeNode> tree);

/// Quick Open: every file fuzzy-matched on its name and its path, best
/// first. Weak matches through scattered letters of folder names are
/// dropped; `matches` highlight the file name. `boost(name)` nudges ranking
/// (open files first on ties).
struct FileMatch {
    ProjectFile      file;
    int              score = 0;
    std::vector<int> matches;
};
[[nodiscard]] std::vector<FileMatch> search_files(std::span<const TreeNode> tree, std::string_view query,
                                                  bool (*is_open)(std::string_view, const void*) = nullptr,
                                                  const void* ctx = nullptr);

} // namespace eemacs::core
