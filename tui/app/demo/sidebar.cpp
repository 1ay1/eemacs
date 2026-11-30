// demo — the project panel in the terminal: rows from core's project tree,
// what's open, what a click does.

#include "demo/reduce.hpp"

#include <eemacs/tui/core/glyphs.hpp>

#include <eemacs/core/clipboard.hpp>
#include <eemacs/core/tree_menu.hpp>

namespace demo {

Sidebar sidebar_of(const Model& m) {
    const auto tree = eemacs::core::sample_project();
    const Window* sel = find_window(m.tree.root, m.selected);
    Sidebar s{.title = "EEMACS", .branch = std::string("main"), .top = m.sidebar_top};
    const auto* menu_for = std::get_if<overlay::TreeMenu>(&m.overlay);
    // filtering: core's rows with their matched letters; folders all open
    const bool filtering = m.tree_filter && !m.tree_filter->query.empty();
    const auto filtered = filtering ? eemacs::core::filter_tree(tree, m.tree_filter->query) : eemacs::core::TreeFilter{};
    if (m.tree_filter) {
        s.filter = Sidebar::Filter{.query = m.tree_filter->query,
                                   .count = filtering ? eemacs::core::filter_count(filtered.files, beginner(m)) : std::string(),
                                   .typing = m.tree_filter->typing};
        if (filtering && filtered.files > 0) s.cursor = m.tree_filter->cursor;
    }
    const auto rows = filtering ? filtered.rows : visible_tree(m);
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const auto k = static_cast<std::size_t>(rows[r]);
        const auto& n = tree[k];
        const Buffer* b = n.dir ? nullptr : buffer_named(m, n.name);
        s.rows.push_back({
            .depth = n.depth,
            .name = std::string(n.name),
            .dir = n.dir,
            .open = n.dir && (filtering || (k < m.tree_open.size() && m.tree_open[k])),
            .git = n.git,
            .modified = b && b->info.modified,
            .current = !n.dir && sel && sel->buffer.name == n.name,
            .marked = menu_for && menu_for->row == static_cast<int>(s.rows.size()),
            .matches = filtering ? filtered.matches[r] : std::vector<int>{},
        });
    }
    return s;
}

void start_tree_filter(Model& m) {
    m.sidebar = true;   // filtering a hidden panel would be invisible
    m.overlay = overlay::None{};
    if (m.tree_filter) m.tree_filter->typing = true;
    else m.tree_filter = Model::TreeFilterState{};
    m.sidebar_top = 0;
    if (beginner(m)) message(m, "Type part of a file name \u00B7 \u2191\u2193 choose \u00B7 Enter open \u00B7 Esc clear", echo::Severity::hint);
}

void stop_tree_filter(Model& m) {
    m.tree_filter.reset();
    m.sidebar_top = 0;
}

bool tree_filter_key(Model& m, const maya::KeyEvent& k) {
    if (!m.tree_filter || !m.tree_filter->typing) return false;
    auto& f = *m.tree_filter;
    const auto refilter = [&] {
        // the strongest match gets the keyboard row, and the panel scrolls back to the top
        const auto r = eemacs::core::filter_tree(eemacs::core::sample_project(), f.query);
        f.cursor = r.best ? static_cast<int>(*r.best) : 0;
        m.sidebar_top = std::max(0, f.cursor - 8);
    };
    const auto* sk = std::get_if<maya::SpecialKey>(&k.key);
    const auto* ck = std::get_if<maya::CharKey>(&k.key);
    if (sk && *sk == maya::SpecialKey::Escape) { stop_tree_filter(m); return true; }
    if (ck && k.mods.ctrl && (ck->codepoint == U'g' || ck->codepoint == U'G')) { stop_tree_filter(m); return true; }
    if (sk && *sk == maya::SpecialKey::Backspace) {
        if (f.query.empty()) { stop_tree_filter(m); return true; }
        std::size_t cut = f.query.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(f.query[cut]) & 0xC0) == 0x80) --cut;
        f.query.erase(cut);
        refilter();
        return true;
    }
    const auto rows = visible_tree(m);
    const auto tree = eemacs::core::sample_project();
    const auto step = [&](int d) {   // up/down over the files (folders are just context)
        for (int i = f.cursor + d; i >= 0 && i < static_cast<int>(rows.size()); i += d)
            if (!tree[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])].dir) { f.cursor = i; break; }
        m.sidebar_top = std::clamp(m.sidebar_top, std::max(0, f.cursor - 12), f.cursor);
    };
    if (sk && *sk == maya::SpecialKey::Down) { step(1); return true; }
    if (sk && *sk == maya::SpecialKey::Up) { step(-1); return true; }
    if (sk && *sk == maya::SpecialKey::Enter) {
        if (f.query.empty() || f.cursor >= static_cast<int>(rows.size())) { stop_tree_filter(m); return true; }
        const int row = f.cursor;
        f.typing = false;   // the filter stays up; keys go back to the file
        activate_tree(m, row);
        return true;
    }
    if (ck && !k.mods.ctrl && !k.mods.alt && ck->codepoint >= 0x20 && ck->codepoint < 0x7F) {
        f.query += static_cast<char>(ck->codepoint);   // file names here are ASCII
        refilter();
        return true;
    }
    return false;
}

void activate_tree(Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const auto& n = eemacs::core::sample_project()[i];
    if (n.dir) {
        if (m.tree_filter && !m.tree_filter->query.empty()) return;   // folders stay open while filtering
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
            Command::settings,        Command::magit_status, Command::toggle_profile /* the footer link */};
}

std::vector<const Buffer*> welcome_recent(const Model& m) {
    std::vector<const Buffer*> out;
    for (const auto& b : m.buffers)
        if (!hidden_for(m, b) && !is_page(b.info.name)) out.push_back(&b);
    return out;
}

// ── right-click on a row ────────────────────────────────────────────────────────────

namespace {

using eemacs::core::TreeAction;
using eemacs::core::TreeMenuRow;

[[nodiscard]] std::vector<TreeMenuRow> tree_items(const Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return {};
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const auto& n = eemacs::core::sample_project()[i];
    // a terminal can't tell which desktop it's on; "File Manager" reads right everywhere
    return eemacs::core::tree_menu({.name = n.name,
                                    .dir = n.dir,
                                    .open = n.dir && i < m.tree_open.size() && m.tree_open[i],
                                    .emacs = !beginner(m)});
}

} // namespace

std::vector<menu::Entry> tree_menu_entries(const Model& m, int row) {
    std::vector<menu::Entry> out;
    for (auto& r : tree_items(m, row)) {
        switch (r.kind) {
        case TreeMenuRow::Kind::header: out.push_back(menu::Header{std::move(r.label)}); break;
        case TreeMenuRow::Kind::separator: out.push_back(menu::Separator{}); break;
        case TreeMenuRow::Kind::item: out.push_back(menu::Item{.label = std::move(r.label), .keys = std::move(r.keys)}); break;
        }
    }
    return out;
}

Cmd activate_tree_menu(Model& m, int row, int item) {
    const auto items = tree_items(m, row);
    m.overlay = overlay::None{};
    if (item < 0 || item >= static_cast<int>(items.size())) return {};
    const auto action = items[static_cast<std::size_t>(item)].action;
    if (!action) return {};
    const auto i = static_cast<std::size_t>(visible_tree(m)[static_cast<std::size_t>(row)]);
    const auto tree = eemacs::core::sample_project();
    // copying a path and the file-system actions only say something
    const std::string path = eemacs::core::path_of(tree, i);
    if (auto e = eemacs::core::tree_echo(*action, path, beginner(m), false)) {
        message(m, std::move(e->text), e->success ? echo::Severity::info : echo::Severity::hint);
        if (auto clip = eemacs::core::tree_clipboard(*action, path)) return maya::WriteClipboard{std::move(*clip)};
        return {};
    }
    switch (*action) {
    case TreeAction::open_side: {
        const Buffer* b = buffer_named(m, tree[i].name);
        if (!b) break;   // falls through to open: says it isn't loaded
        Cmd c = run(m, Command::split_right);
        if (Window* w = selected_window(m)) show(m, *w, *b);
        return c;
    }
    case TreeAction::collapse_all: std::ranges::fill(m.tree_open, false); return {};
    default: break;
    }
    activate_tree(m, row);   // open, toggle (and open_side of a file the preview doesn't have)
    return {};
}

Page welcome_page(const Model& m) {
    const bool easy = beginner(m);
    Page p{.tagline = easy ? "A fast, friendly editor with the power of Emacs underneath. "
                             "Everything is a click or a search away \u2014 no Lisp required."
                           : "Emacs in your terminal, with a modern face. Every key, every command, every buffer."};
    const auto cmds = welcome_commands();
    // nerd-font icons, like the rest of the terminal chrome: search, file, files, columns, gear, branch
    const std::string_view icons[] = {glyph::search, glyph::file, "\uf0c5", "\uf0db", "\uf013", glyph::branch};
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
