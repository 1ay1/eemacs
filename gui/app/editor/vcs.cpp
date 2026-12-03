// eemacs::app — git status in the panel, change bars in the gutter.

#include "editor/vcs.hpp"

#include "editor/commands.hpp"

#include <filesystem>
#include <set>

namespace eemacs::app {

void refresh_git(Model& m) {
    if (!g_project) return;
    m.git = std::make_shared<const eemacs::core::GitStatus>(eemacs::core::git_status(g_project->root()));
    m.bars.reset(g_project->root(), m.git);
}

char git_mark(const Model& m, std::size_t i) {
    if (!m.git || !g_project) return 0;
    const auto it = m.git->find(eemacs::core::path_of(g_project->tree(), i));
    return it == m.git->end() ? 0 : it->second;
}

void rescan_project(Model& m) {
    if (!g_project) return;
    adopt_scan(m, std::make_shared<const eemacs::core::Project>(eemacs::core::Project::scan(g_project->root())),
               eemacs::core::git_status(g_project->root()));
}

void adopt_scan(Model& m, std::shared_ptr<const eemacs::core::Project> project, eemacs::core::GitStatus git) {
    if (!g_project || !project || project->root() != g_project->root()) return;
    std::set<std::string> open;   // by path: indices move when files come and go
    const auto old = g_project->tree();
    for (std::size_t i = 0; i < old.size() && i < m.tree_open.size(); ++i)
        if (old[i].dir && m.tree_open[i]) open.insert(eemacs::core::path_of(old, i));
    g_project = std::move(project);
    const auto now = g_project->tree();
    m.tree_open.assign(now.size(), false);
    for (std::size_t i = 0; i < now.size(); ++i)
        if (now[i].dir) m.tree_open[i] = open.contains(eemacs::core::path_of(now, i));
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
    for (std::size_t i = 0; i < now.size(); ++i)   // every folder above the file
        if (now[i].dir && want.starts_with(eemacs::core::path_of(now, i) + "/")) m.tree_open[i] = true;
}

void apply_change_bars(Model& m, Window& w, const std::string& file) {
    // core decides the bars (shared with the terminal); the GUI only maps them
    w.vp.fringe.clear();
    for (const auto& c : m.bars.of(file, w.vp.text->doc))
        w.vp.fringe.push_back({c.line, c.kind == eemacs::core::ChangeKind::added      ? FringeMark::added
                                       : c.kind == eemacs::core::ChangeKind::modified ? FringeMark::modified
                                                                                     : FringeMark::removed});
}

} // namespace eemacs::app
