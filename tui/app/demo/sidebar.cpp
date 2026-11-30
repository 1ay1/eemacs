// demo — the project panel in the terminal: rows from core's project tree,
// what's open, what a click does.

#include "demo/reduce.hpp"

#include <eemacs/tui/core/glyphs.hpp>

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

// ── the start page ──────────────────────────────────────────────────────────────────

std::vector<Command> welcome_commands() {
    return {Command::execute_command, Command::quick_open, Command::switch_buffer, Command::split_right,
            Command::load_theme,      Command::magit_status, Command::toggle_profile /* the footer link */};
}

std::vector<const Buffer*> welcome_recent(const Model& m) {
    std::vector<const Buffer*> out;
    for (const auto& b : m.buffers)
        if (!hidden_for(m, b) && b.info.name != "Welcome") out.push_back(&b);
    return out;
}

Page welcome_page(const Model& m) {
    const bool easy = beginner(m);
    Page p{.tagline = easy ? "A fast, friendly editor with the power of Emacs underneath. "
                             "Everything is a click or a search away \u2014 no Lisp required."
                           : "Emacs in your terminal, with a modern face. Every key, every command, every buffer."};
    const auto cmds = welcome_commands();
    // nerd-font icons, like the rest of the terminal chrome: search, file, files, columns, brush, branch
    const std::string_view icons[] = {glyph::search, glyph::file, "\uf0c5", "\uf0db", "\uf1fc", glyph::branch};
    for (std::size_t i = 0; i + 1 < cmds.size(); ++i) {
        const CommandInfo& ci = info(cmds[i]);
        std::string title(easy ? ci.title : ci.name);
        if (title.ends_with("\u2026")) title.resize(title.size() - 3);
        p.actions.push_back({std::string(icons[i]), std::move(title), std::string(easy ? ci.summary : ci.doc),
                             keys_for(m, cmds[i])});
    }
    p.actions.push_back({"", "", "", ""});   // the footer link's slot
    for (const Buffer* b : welcome_recent(m)) {
        std::string where;
        for (const auto& d : b->info.dirs) where += (where.empty() ? "" : "/") + d;
        p.recent.push_back({b->info.name, where.empty() ? "open" : where});
    }
    p.footer = easy ? "Coming from Emacs?" : "Prefer plain names?";
    p.footer_link = easy ? "Turn on Emacs Mode" : "Turn off Emacs Mode";
    return p;
}

} // namespace demo
