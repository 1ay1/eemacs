// eemacs::app — git status in the panel, change bars in the gutter.

#include "editor/vcs.hpp"

#include "editor/commands.hpp"
#include "editor/reduce.hpp"
#include "editor/watch.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

#include <eemacs/core/remote.hpp>

namespace eemacs::app {

Cmd read_wanted(Model& m) {
    std::vector<Cmd> tasks;
    if (!g_project) return {};
    const std::string root = g_project->root().string();
    if (std::exchange(m.rescan_wanted, false)) {
        m.rescanning = true;
        // the newest scan wins when saves or focus changes come quickly
        tasks.push_back(Cmd::task(mayag::TaskKey{"rescan"},
                                  [](mayag::Sink<Msg> out, std::string dir) {
                                      auto git = eemacs::core::git_status(dir);
                                      out.send(Rescanned{mayag::Shared<eemacs::core::Project>::make(eemacs::core::Project::scan(dir)),
                                                         std::move(git)});
                                  },
                                  root));
    }
    if (auto files = m.bars.take_missing(); !files.empty()) {
        ++m.heads_reading;
        tasks.push_back(Cmd::task(
            [](mayag::Sink<Msg> out, std::uint64_t generation, std::string dir, std::vector<std::string> rels) {
                HeadsRead r{.generation = generation, .files = {}};
                for (auto& rel : rels) {
                    auto lines = eemacs::core::git_head_lines(dir, rel);
                    r.files.push_back({std::move(rel), std::move(lines)});
                }
                out.send(std::move(r));
            },
            m.bars.generation(), root, std::move(files)));
    }
    // a long file's diff, one at a time: what was typed meanwhile asks again
    if (!m.diffing)
        if (auto d = m.bars.take_diff()) {
            m.diffing = true;
            ++m.heads_reading;
            tasks.push_back(Cmd::task(
                [](mayag::Sink<Msg> out, mayag::Shared<eemacs::core::ChangeBars::Diff> want) {
                    auto d = want.get();
                    d.run();
                    out.send(Diffed{mayag::Shared<eemacs::core::ChangeBars::Diff>::make(std::move(d))});
                },
                mayag::Shared<eemacs::core::ChangeBars::Diff>::make(std::move(*d))));
        }
    return Cmd::batch(std::move(tasks));
}

char git_mark(const Model& m, std::size_t i) {
    if (!m.git || !g_project) return 0;
    const auto it = m.git->find(eemacs::core::path_of(g_project->tree(), i));
    return it == m.git->end() ? 0 : it->second;
}

namespace {

/// f(index, path from the root) for every folder, in one pass.
template <class F> void each_folder(std::span<const TreeNode> tree, F f) {
    std::string path;
    std::vector<std::size_t> ends;   // where the path stops, per depth
    for (std::size_t i = 0; i < tree.size(); ++i) {
        const auto depth = static_cast<std::size_t>(tree[i].depth);
        ends.resize(depth);
        path.resize(depth ? ends[depth - 1] : 0);
        if (depth) path += '/';
        path += tree[i].name;
        ends.push_back(path.size());
        if (tree[i].dir) f(i, path);
    }
}

} // namespace

void adopt_scan(Model& m, std::shared_ptr<const eemacs::core::Project> project, eemacs::core::GitStatus git) {
    if (!g_project || !project || project->root() != g_project->root()) return;
    const auto old = g_project->tree(), now = project->tree();
    // usually nothing came or went: the panel stays as it is
    // (a server's project carries its branch, read with it)
    if (eemacs::core::remote::place(project->root().string()) || !std::ranges::equal(old, now, [](const auto& a, const auto& b) {
            return a.depth == b.depth && a.dir == b.dir && a.name == b.name;
        })) {
        std::set<std::string> open;   // by path: indices move when files come and go
        each_folder(old, [&](std::size_t i, const std::string& path) {
            if (i < m.tree_open.size() && m.tree_open[i]) open.insert(path);
        });
        m.tree_open.assign(now.size(), false);
        each_folder(now, [&](std::size_t i, const std::string& path) { m.tree_open[i] = open.contains(path); });
        g_project = std::move(project);
    }
    // every folder but the ignored ones (a build's, with its thousands of
    // files a minute), and git's own: a commit or a checkout elsewhere
    std::vector<std::string> dirs{g_project->root().string(), (g_project->root() / ".git").string()};
    const auto tree = g_project->tree();
    each_folder(tree, [&](std::size_t i, const std::string& path) {
        if (!tree[i].ignored) dirs.push_back((g_project->root() / path).string());
    });
    watch::folders(std::move(dirs));
    m.git = std::make_shared<const eemacs::core::GitStatus>(std::move(git));
    m.bars.reset(g_project->root(), m.git);
}

void reveal_in_tree(Model& m, const std::string& file) {
    if (!g_project) return;
    std::error_code ec;
    const auto rel = std::filesystem::relative(file, g_project->root(), ec);
    if (ec || rel.empty() || rel.native().starts_with("..")) return;
    const std::string want = rel.generic_string();
    const auto now = g_project->tree();
    m.tree_open.resize(now.size(), false);
    each_folder(now, [&](std::size_t i, const std::string& path) {   // every folder above the file
        if (want.starts_with(path + "/")) m.tree_open[i] = true;
    });
}

void apply_change_bars(Model& m, Window& w, const std::string& file) {
    // core decides the bars (shared with the terminal); the GUI only maps them
    w.vp.fringe.clear();
    w.vp.all_new = false;
    if (look_opt(m, eemacs::core::Setting::change_bars) == 0) return;   // Settings › Editor › Change marks
    w.vp.all_new = m.bars.all_new(file);
    for (const auto& c : m.bars.of(file, w.vp.text->doc, eemacs::core::ChangeBars::Head::elsewhere))
        w.vp.fringe.push_back({c.line, c.kind == eemacs::core::ChangeKind::added      ? FringeMark::added
                                       : c.kind == eemacs::core::ChangeKind::modified ? FringeMark::modified
                                                                                     : FringeMark::removed});
}

} // namespace eemacs::app
