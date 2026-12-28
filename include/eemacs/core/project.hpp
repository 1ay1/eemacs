#pragma once
// eemacs::core — the project tree, as both frontends' project panels and
// Quick Open see it. Depth-first: a directory's children follow it with
// depth + 1. Until a real file system is wired in, `sample_project()` is the
// demo's project (the eemacs repo itself).

#include <deque>
#include <filesystem>
#include <optional>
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
    bool             ignored = false;   // .gitignore names it (or a folder above it): shown, quieter, not in Quick Open
};

[[nodiscard]] std::span<const TreeNode> sample_project() noexcept;

/// A folder on disk as a project tree: directories first, then files, each
/// alphabetically (case-insensitive). Everything on disk is in it but `.git`;
/// what the top-level .gitignore names is marked `ignored`. Owns the names its nodes view.
class Project {
  public:
    Project() = default;
    Project(Project&&) noexcept = default;   // a deque's elements stay put when it moves
    Project& operator=(Project&&) noexcept = default;
    Project(const Project&) = delete;        // nodes view names_: share by pointer instead
    Project& operator=(const Project&) = delete;
    /// Scan `root` (at most `limit` entries; huge trees stop there), down to
    /// `levels` of folders: 1 is what the panel shows at first, read in a
    /// millisecond however big the folder is.
    [[nodiscard]] static Project scan(const std::filesystem::path& root, std::size_t limit = 200000, int levels = 1 << 20);
    /// The project a path is in: the nearest folder above it holding .git
    /// (or the folder itself, or the file's folder, when none does).
    [[nodiscard]] static std::filesystem::path root_of(const std::filesystem::path& p);
    /// A project nothing of which has been read yet (one on a server, while its tree is on the way).
    [[nodiscard]] static Project unread(std::filesystem::path root) { Project p; p.root_ = std::move(root); p.read_ = false; return p; }
    /// False when it couldn't be read: its server is away.
    [[nodiscard]] bool read() const noexcept { return read_; }

    [[nodiscard]] std::span<const TreeNode> tree() const noexcept { return nodes_; }
    [[nodiscard]] const std::filesystem::path& root() const noexcept { return root_; }
    [[nodiscard]] std::string name() const { return root_.filename().string(); }
    [[nodiscard]] bool truncated() const noexcept { return truncated_; }
    /// The checked-out git branch ("main"), a short hash when detached, or
    /// nothing outside git. Read from .git/HEAD: no process is spawned.
    [[nodiscard]] std::optional<std::string> branch() const;
    /// Node i's absolute path.
    [[nodiscard]] std::filesystem::path absolute(std::size_t i) const;
    /// The node for an absolute path, if it's in the tree.
    [[nodiscard]] std::optional<std::size_t> find(const std::filesystem::path& abs) const;

  private:
    std::filesystem::path   root_;
    bool find_far(const std::string& host, const std::string& path, std::size_t limit, int levels);

    std::deque<std::string> names_;   // stable: nodes view them
    std::vector<TreeNode>   nodes_;
    bool                    truncated_ = false;
    bool                    read_ = true;
    std::string             head_;    // a remote project's .git/HEAD, read with its tree
};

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

/// The project panel's filter: files whose NAME fuzzy-matches `query`, with
/// the folders above them (so each match keeps its place in the tree), in
/// tree order. A '/' adds folders: "src/tac" needs the folder path to match
/// "src" and the name "tac"; "tui/" is every file under a folder matching
/// "tui" (folder rows then carry their matched letters too). Folders are shown
/// open whatever their state. An empty query filters nothing (rows is empty:
/// the caller shows the normal tree).
struct TreeFilter {
    std::vector<int>              rows;      // node indices
    std::vector<std::vector<int>> matches;   // parallel to rows: matched name bytes (folders: only with a '/')
    std::optional<std::size_t>    best;      // into rows: the strongest file match (Enter opens it)
    int                           files = 0; // files matched
};
[[nodiscard]] TreeFilter filter_tree(std::span<const TreeNode> tree, std::string_view query);

/// "3 files", "1 file", "No files" (beginners: "No matching files").
[[nodiscard]] std::string filter_count(int files, bool beginner);

} // namespace eemacs::core
