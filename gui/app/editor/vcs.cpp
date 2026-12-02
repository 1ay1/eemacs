// eemacs::app — git status in the panel, change bars in the gutter.

#include "editor/vcs.hpp"

#include "editor/commands.hpp"

#include <set>

namespace eemacs::app {

namespace {

[[nodiscard]] std::optional<std::string> rel_to_project(const std::string& file) {
    if (!g_project || file.empty()) return std::nullopt;
    std::error_code ec;
    const auto rel = std::filesystem::relative(file, g_project->root(), ec);
    if (ec || rel.empty() || rel.native().starts_with("..")) return std::nullopt;
    return rel.generic_string();
}

} // namespace

void refresh_git(Model& m) {
    if (!g_project) return;
    m.git = std::make_shared<const eemacs::core::GitStatus>(eemacs::core::git_status(g_project->root()));
    m.git_head.clear();
    m.git_bars.clear();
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
    m.git_head.clear();
    m.git_bars.clear();
}

void apply_change_bars(Model& m, Window& w, const std::string& file) {
    w.vp.fringe.clear();
    const auto rel = rel_to_project(file);
    if (!rel || !m.git) return;
    const auto st = m.git->find(*rel);
    if (st != m.git->end() && (st->second == '?' || st->second == 'A')) {
        // a new file: every line is added (diff-hl marks it so)
        const int n = w.vp.text->line_count();
        for (int i = 0; i < n; ++i) w.vp.fringe.push_back({i, FringeMark::added});
        return;
    }
    auto head = m.git_head.find(*rel);
    if (head == m.git_head.end())
        head = m.git_head.emplace(*rel, std::make_shared<const std::optional<std::vector<std::string>>>(
                                            eemacs::core::git_head_lines(g_project->root(), *rel))).first;
    if (!*head->second) return;   // not in HEAD
    // the diff reruns only when the document changed (it's shared between windows)
    auto& cached = m.git_bars[*rel];
    if (!cached.doc || !cached.doc->same(w.vp.text->doc)) {
        cached.doc = std::make_shared<const eemacs::core::Document>(w.vp.text->doc);
        cached.bars.clear();
        for (const auto& c : eemacs::core::line_changes(std::span<const std::string>(**head->second), w.vp.text->doc))
            cached.bars.push_back({c.line, c.kind == eemacs::core::ChangeKind::added      ? FringeMark::added
                                           : c.kind == eemacs::core::ChangeKind::modified ? FringeMark::modified
                                                                                         : FringeMark::removed});
    }
    w.vp.fringe = cached.bars;
}

} // namespace eemacs::app
