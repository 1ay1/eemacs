// eemacs::core — a project tree from disk.

#include <eemacs/core/project.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace eemacs::core {

namespace {

/// The top-level .gitignore, the common shapes only: "name", "dir/",
/// "/anchored", "*.ext", "prefix*". Negations and nested files are ignored.
struct Ignore {
    std::vector<std::string> names, anchored, suffixes, prefixes;

    explicit Ignore(const std::filesystem::path& root) {
        std::ifstream in(root / ".gitignore");
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty() || line[0] == '#' || line[0] == '!') continue;
            if (line.back() == '/') line.pop_back();
            if (line.empty()) continue;
            if (line[0] == '/') { anchored.push_back(line.substr(1)); continue; }
            if (line.find('/') != std::string::npos) continue;   // a path pattern: not handled
            if (line.starts_with("*") && line.find('*', 1) == std::string::npos) suffixes.push_back(line.substr(1));
            else if (line.ends_with("*") && line.find('*') == line.size() - 1) prefixes.push_back(line.substr(0, line.size() - 1));
            else if (line.find_first_of("*?[") == std::string::npos) names.push_back(line);
        }
    }

    // git's own store, and an editor's lock on a file being edited (".#main.py", a link to nowhere): never files of the project
    [[nodiscard]] bool hidden(const std::string& name) const { return name == ".git" || name.starts_with(".#"); }
    [[nodiscard]] bool skip(const std::string& name, int depth) const {
        if (std::ranges::find(names, name) != names.end()) return true;
        if (depth == 0 && std::ranges::find(anchored, name) != anchored.end()) return true;
        for (const auto& s : suffixes)
            if (name.ends_with(s)) return true;
        for (const auto& p : prefixes)
            if (name.starts_with(p)) return true;
        return false;
    }
};

[[nodiscard]] bool less_ci(const std::string& a, const std::string& b) {
    return std::ranges::lexicographical_compare(a, b, [](unsigned char x, unsigned char y) {
        return std::tolower(x) < std::tolower(y);
    });
}

} // namespace

std::filesystem::path Project::root_of(const std::filesystem::path& p) {
    std::error_code ec;
    auto abs = std::filesystem::weakly_canonical(std::filesystem::absolute(p, ec), ec);
    const auto start = std::filesystem::is_directory(abs, ec) ? abs : abs.parent_path();
    for (auto d = start; !d.empty(); d = d.parent_path()) {
        if (std::filesystem::exists(d / ".git", ec)) return d;
        if (d == d.root_path()) break;
    }
    return start;
}

Project Project::scan(const std::filesystem::path& root, std::size_t limit, int levels) {
    Project p;
    std::error_code ec;
    p.root_ = std::filesystem::weakly_canonical(std::filesystem::absolute(root, ec), ec);
    const Ignore ignore(p.root_);
    // What .gitignore names is on disk all the same, and the panel shows what
    // is on disk: it is listed, marked `ignored` (drawn quieter, and left out
    // of Quick Open). A build folder can hold more files than the project, so
    // each ignored folder is read up to kIgnoredEach entries and never counts
    // against the project's own limit.
    constexpr std::size_t kIgnoredEach = 20000;
    std::size_t own = 0, in_ignored = 0;   // entries of the project; entries of the ignored folder being read
    const auto walk = [&](const auto& self, const std::filesystem::path& dir, int depth, bool ignored) -> void {
        struct Kid { std::string name; bool dir; bool ignored; };
        std::vector<Kid> kids;
        for (std::filesystem::directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            std::string name = it->path().filename().string();
            if (ignore.hidden(name)) continue;
            std::error_code e2;
            const bool is_dir = it->is_directory(e2) && !it->is_symlink(e2);
            const bool ign = ignored || ignore.skip(name, depth);
            kids.push_back({std::move(name), is_dir, ign});
        }
        ec.clear();
        std::ranges::sort(kids, [](const Kid& a, const Kid& b) {
            if (a.dir != b.dir) return a.dir;   // directories first
            return less_ci(a.name, b.name);
        });
        for (auto& k : kids) {
            if (k.ignored) {
                if (!ignored) in_ignored = 0;   // a new ignored folder (or file) of the project
                if (++in_ignored > kIgnoredEach) { p.truncated_ = true; return; }
            } else if (++own > limit) {
                p.truncated_ = true;
                return;
            }
            p.names_.push_back(std::move(k.name));
            p.nodes_.push_back({depth, p.names_.back(), k.dir, 0, false, k.ignored});
            if (k.dir && depth + 1 < levels) self(self, dir / p.names_.back(), depth + 1, k.ignored);
        }
    };
    walk(walk, p.root_, 0, false);
    return p;
}

std::filesystem::path Project::absolute(std::size_t i) const { return root_ / path_of(nodes_, i); }

std::optional<std::string> Project::branch() const {
    std::ifstream in(root_ / ".git" / "HEAD");
    std::string head;
    if (!std::getline(in, head)) return std::nullopt;
    constexpr std::string_view ref = "ref: refs/heads/";
    if (head.starts_with(ref)) return head.substr(ref.size());
    if (head.size() >= 7) return head.substr(0, 7);
    return std::nullopt;
}

std::optional<std::size_t> Project::find(const std::filesystem::path& abs) const {
    std::error_code ec;
    const auto rel = std::filesystem::relative(abs, root_, ec);
    if (ec || rel.empty() || rel.native().starts_with("..")) return std::nullopt;
    // walk down the tree one component at a time
    std::size_t i = 0;
    int depth = 0;
    std::optional<std::size_t> hit;
    for (const auto& part : rel) {
        hit.reset();
        const std::string name = part.string();
        for (; i < nodes_.size() && nodes_[i].depth >= depth; ++i)
            if (nodes_[i].depth == depth && nodes_[i].name == name) { hit = i; break; }
        if (!hit) return std::nullopt;
        ++i;
        ++depth;
    }
    return hit;
}

} // namespace eemacs::core
