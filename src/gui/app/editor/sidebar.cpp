// eemacs::app — the project panel: a sample project, what's open, what a click does.

#include "editor/backend.hpp"
#include "editor/reduce.hpp"
#include "editor/vcs.hpp"

#include <cctype>
#include <filesystem>

#include <eemacs/core/clipboard.hpp>
#include <eemacs/core/remote.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/tree_menu.hpp>


namespace eemacs::app {

Sidebar sidebar_of(const Model& m) {
    const auto tree = project_tree();
    const Window* sel = find_window(m.tree, m.selected);
    std::string title = "EEMACS";
    std::optional<std::string> branch = std::string("main");
    if (g_project) {
        title = g_project->name();
        for (char& ch : title) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        branch = m.branch;
    }
    Sidebar s{.title = std::move(title), .branch = std::move(branch), .scroll = m.sidebar_scroll};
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
    if (!filtering && m.tree_cursor) s.cursor = m.tree_cursor;   // the panel has the keys: the row they are on
    const auto rows = filtering ? filtered.rows : visible_tree(m);
    // by path, not name: a project has many README.md
    const auto is_file = [&](std::size_t i, std::string_view file) {
        return g_project && file.ends_with(tree[i].name) && g_project->absolute(i) == file;
    };
    const auto* shown = m.snapshot && sel ? m.snapshot->window(static_cast<int>(std::to_underlying(sel->id))) : nullptr;
    const auto* shown_buffer = shown ? m.snapshot->buffer(shown->buffer) : nullptr;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const auto i = static_cast<std::size_t>(rows[r]);
        const TreeNode& n = tree[i];
        const Buffer* b = n.dir ? nullptr : buffer_named(m, n.name);
        bool modified = b && b->info.modified;
        if (m.snapshot && !n.dir)   // what Lisp says about its file buffers
            for (const auto& t : m.snapshot->all_buffers)
                if (is_file(i, t.file)) modified = t.modified;
        const bool marked = menu_for && menu_for->row == static_cast<int>(s.rows.size());
        s.rows.push_back({
            .depth = n.depth,
            .name = std::string(n.name),
            .dir = n.dir,
            .open = n.dir && (filtering || m.tree_open[i]),
            .git = g_project ? git_mark(m, i) : n.git,
            .ignored = n.ignored,
            .modified = modified,
            .current = !n.dir && (m.snapshot ? shown_buffer && is_file(i, shown_buffer->file) : sel && sel->buffer.name == n.name),
            .marked = marked,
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
    m.sidebar_scroll->scroll_to({0, 0});
}

void stop_tree_filter(Model& m) {
    m.tree_filter.reset();
    m.sidebar_scroll->scroll_to({0, 0});
}

namespace {

void refilter(Model& m) {
    auto& f = *m.tree_filter;
    const auto r = eemacs::core::filter_tree(project_tree(), f.query);
    f.cursor = r.best ? static_cast<int>(*r.best) : 0;   // the strongest match gets the keyboard row
    m.sidebar_scroll->scroll_to({0, 0});
}

} // namespace

bool tree_filter_key(Model& m, const mayag::KeyEvent& k) {
    if (!m.tree_filter || !m.tree_filter->typing) return false;
    auto& f = *m.tree_filter;
    using mayag::Key;
    if (k.key == Key::escape || (k.key == Key::g && k.mods.ctrl)) { stop_tree_filter(m); return true; }
    if (k.mods.ctrl || k.mods.alt || k.mods.super) return false;
    if (k.key == Key::backspace) {
        if (f.query.empty()) { stop_tree_filter(m); return true; }
        f.query.pop_back();   // names here are ASCII
        refilter(m);
        return true;
    }
    const auto rows = visible_tree(m);
    const auto step = [&](int d) {   // up/down over the files (folders are just context)
        for (int i = f.cursor + d; i >= 0 && i < static_cast<int>(rows.size()); i += d)
            if (!project_tree()[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])].dir) { f.cursor = i; break; }
    };
    if (k.key == Key::down) { step(1); return true; }
    if (k.key == Key::up) { step(-1); return true; }
    if (k.key == Key::enter) {
        if (f.query.empty() || f.cursor >= static_cast<int>(rows.size())) { stop_tree_filter(m); return true; }
        f.typing = false;   // the filter stays shown; keys go back to the file
        activate_tree(m, f.cursor);
        return true;
    }
    // printable keys arrive as Typed text (tree_filter_text); swallow them here so they don't move point
    return (k.key >= Key::a && k.key <= Key::z) || (k.key >= Key::n0 && k.key <= Key::n9) || k.key == Key::space ||
           k.key == Key::period || k.key == Key::minus || k.key == Key::slash;
}

bool tree_filter_text(Model& m, std::string_view text) {
    if (!m.tree_filter || !m.tree_filter->typing) return false;
    for (const char ch : text)
        if (static_cast<unsigned char>(ch) >= 0x20 && static_cast<unsigned char>(ch) < 0x7F) m.tree_filter->query += ch;
    refilter(m);
    return true;
}

void activate_tree(Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    if (n.dir) {
        if (m.tree_filter && !m.tree_filter->query.empty()) return;   // folders stay open while filtering
        m.tree_open[i] = !m.tree_open[i];
        return;
    }
    if (g_project && g_engine) {   // Lisp visits the file (find-file-hook, modes, all of it)
        std::string path;
        for (const char c : g_project->absolute(i).string()) {
            if (c == '"' || c == '\\') path += '\\';
            path += c;
        }
        g_engine->post("(eemacs-open-from-panel \"" + path + "\")");
        return;
    }
    Window* w = selected_window(m);
    if (const Buffer* b = buffer_named(m, n.name); b && w) {
        const bool was_page = is_page(w->buffer.name);
        show(*w, *b);
        if (was_page) w->display = Display{};   // code gets the code look back
        return;
    }
    message(m, beginner(m) ? "This preview only has a few files \u2014 try text_area.cpp or README.md"
                           : "find-file: " + std::string(n.name) + " (widget bench: sample files only)",
            echo::Severity::hint);
}

// ── right-click on a row ────────────────────────────────────────────────────────────

namespace {

using eemacs::core::TreeAction;
using eemacs::core::TreeMenuRow;

/// The project is on a server (its files can be copied from and to here).
[[nodiscard]] bool away_project() { return g_project && eemacs::core::remote::place(g_project->root().string()).has_value(); }

/// core's rows for `row` (empty when it isn't a row).
[[nodiscard]] std::vector<TreeMenuRow> tree_items(const Model& m, int row) {
    const bool live = on_engine(m) && g_engine && g_project;
    if (row == -1 && g_project) {   // the project's own folder
        const std::string name = g_project->name();
        return eemacs::core::tree_menu({.name = name, .dir = true, .emacs = !beginner(m), .mac = m.keymap == mayag::Keymap::mac,
                                        .live = live, .root = true, .can_paste = m.tree_clip.has_value(), .away = away_project()});
    }
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return {};
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    return eemacs::core::tree_menu({.name = n.name,
                                    .dir = n.dir,
                                    .open = n.dir && m.tree_open[i],
                                    .emacs = !beginner(m),
                                    .mac = m.keymap == mayag::Keymap::mac,
                                    .live = live,
                                    .can_paste = m.tree_clip.has_value(),
                                    .away = away_project()});
}

} // namespace

std::vector<menu::Entry> tree_menu_entries(const Model& m, int row) {
    std::vector<menu::Entry> out;
    for (auto& r : tree_items(m, row)) {
        switch (r.kind) {
        case TreeMenuRow::Kind::header: out.push_back(menu::Header{std::move(r.label)}); break;
        case TreeMenuRow::Kind::separator: out.push_back(menu::Separator{}); break;
        case TreeMenuRow::Kind::item:
            out.push_back(menu::Item{std::move(r.label), std::move(r.keys), true, menu::Check::none, false});
            break;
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
    const bool root = row < 0;   // the project's own folder
    const auto i = root ? std::size_t{0} : static_cast<std::size_t>(visible_tree(m)[static_cast<std::size_t>(row)]);
    const TreeNode n = root ? TreeNode{0, {}, true, 0, true} : project_tree()[i];
    const std::string path = root ? std::string() : eemacs::core::path_of(project_tree(), i);
    // the engine: the file system is real; each action is a Lisp command
    if (on_engine(m) && g_engine && g_project) {
        const std::string abs = root ? g_project->root().string() : (g_project->root() / path).string();
        const std::string dir = n.dir ? abs : std::filesystem::path(abs).parent_path().string();
        const auto q = [](std::string_view s) { return eemacs::core::mouse::lisp_str(s); };
        const auto call = [&](std::string_view fn, const std::string& arg) {
            g_engine->post("(eemacs--leave-prompt (" + std::string(fn) + " " + q(arg) + "))");
        };
        switch (*action) {
        case TreeAction::new_file: call("eemacs-panel-new-file", dir + "/"); return {};
        case TreeAction::new_folder: call("eemacs-panel-new-folder", dir + "/"); return {};
        case TreeAction::rename: call("eemacs-panel-rename-file", abs); return {};
        case TreeAction::remove: call("eemacs-panel-delete-file", abs); return {};
        case TreeAction::reveal: call("eemacs-panel-reveal-file", abs); return {};
        case TreeAction::open: call("eemacs-open-from-panel", abs); return {};
        case TreeAction::open_side: call("eemacs-open-to-side", abs); return {};
        case TreeAction::find_in: call("eemacs-find-in-folder", dir + "/"); return {};
        case TreeAction::terminal: call("eemacs-terminal-here", dir + "/"); return {};
        case TreeAction::duplicate: call("eemacs-panel-duplicate-file", abs); return {};
        case TreeAction::upload: call("eemacs-panel-upload", dir + "/"); return {};
        case TreeAction::download: call("eemacs-download", abs); return {};
        case TreeAction::cut:
        case TreeAction::copy:
            m.tree_clip = Model::TreeClip{abs, *action == TreeAction::cut};
            message(m, (m.tree_clip->cut ? "Cut " : "Copied ") + std::string(n.name) + ": Paste puts it in a folder", echo::Severity::hint);
            return {};
        case TreeAction::paste:
            if (m.tree_clip)
                g_engine->post("(eemacs--leave-prompt (eemacs-panel-paste-file " + q(m.tree_clip->path) + " " + q(dir) + (m.tree_clip->cut ? " t))" : " nil))"));
            if (m.tree_clip && m.tree_clip->cut) m.tree_clip.reset();   // it moved
            return {};
        // (a kill in Lisp: the OS clipboard gets it from there, and Paste in a file has it too)
        case TreeAction::copy_path:
            message(m, beginner(m) ? "Copied " + abs : "Copied to kill ring: " + abs, echo::Severity::success);
            g_engine->post("(kill-new " + q(abs) + ")");
            return {};
        case TreeAction::copy_relative:
            message(m, "Copied " + path, echo::Severity::success);
            g_engine->post("(kill-new " + q(path) + ")");
            return {};
        default: break;   // toggle, collapse, open to the side: the panel's own
        }
    }
    // the preview: copying a path says something; the file system isn't there
    if (auto e = eemacs::core::tree_echo(*action, path, beginner(m), m.keymap == mayag::Keymap::mac)) {
        message(m, std::move(e->text), e->success ? echo::Severity::success : echo::Severity::hint);
        if (auto clip = eemacs::core::tree_clipboard(*action, path)) return mayag::WriteClipboard{std::move(*clip)};
        return {};
    }
    switch (*action) {
    case TreeAction::open: activate_tree(m, row); break;
    case TreeAction::open_side: {
        const Buffer* b = buffer_named(m, n.name);
        if (!b) { activate_tree(m, row); break; }   // says it isn't loaded
        Cmd c = run(m, Command::split_right);
        if (Window* w = selected_window(m)) { show(*w, *b); w->display = Display{}; }
        return c;
    }
    case TreeAction::toggle: if (!root) m.tree_open[i] = !m.tree_open[i]; break;
    case TreeAction::collapse_all: std::ranges::fill(m.tree_open, false); break;
    default: break;
    }
    return {};
}

// ── the keyboard in the panel ───────────────────────────────────────────────────────
// A click on a folder leaves the keys with the panel (a file's click opens
// it, and the keys are the file's): the arrows walk the rows, Enter opens,
// and any key that isn't the panel's hands them back to the file.

namespace {

[[nodiscard]] bool printable(const mayag::KeyEvent& k) {
    using mayag::Key;
    return (k.key >= Key::a && k.key <= Key::z) || (k.key >= Key::n0 && k.key <= Key::n9) || k.key == Key::period ||
           k.key == Key::minus || k.key == Key::slash || k.key == Key::equal;
}

void reveal_tree_row(Model& m, int row) {
    auto& s = *m.sidebar_scroll;
    if (s.viewport.y <= 0) return;
    const float h = m.look.tree_row + 1, top = static_cast<float>(row) * h;   // (a gap of one between rows)
    float y = s.offset.y;
    if (top < y) y = top;
    else if (top + 2 * h > y + s.viewport.y) y = top + 2 * h - s.viewport.y;
    // (as long as the list is now: a folder just opened has not been measured yet)
    y = std::clamp(y, 0.0f, std::max(0.0f, static_cast<float>(visible_tree(m).size()) * h + 12 - s.viewport.y));
    if (y != s.offset.y) s.offset.y = y;
}

[[nodiscard]] Cmd tree_do(Model& m, int row, TreeAction a) {
    const auto items = tree_items(m, row);
    for (std::size_t k = 0; k < items.size(); ++k)
        if (items[k].action == a) return activate_tree_menu(m, row, static_cast<int>(k));
    return {};
}

/// The row the tree shows `file` in, -1 when it doesn't.
[[nodiscard]] int tree_row_of(const Model& m, const std::string& file) {
    if (!g_project || file.empty()) return -1;
    const auto rows = visible_tree(m);
    for (std::size_t r = 0; r < rows.size(); ++r)
        if (const auto i = static_cast<std::size_t>(rows[r]); !project_tree()[i].dir && g_project->absolute(i) == file) return static_cast<int>(r);
    return -1;
}

} // namespace

std::optional<std::string> folder_at(const Model& m, mayag::Vec2 at) {
    if (!g_project || !m.sidebar_rect.ready() || !m.sidebar_scroll) return std::nullopt;
    const mayag::Vec2 o = m.sidebar_rect.position.target(), s = m.sidebar_rect.extent.target();
    if (at.x < o.x || at.x >= o.x + s.x || at.y < o.y || at.y >= o.y + s.y) return std::nullopt;
    const auto rows = visible_tree(m);
    const float row = (at.y - o.y - 2 + m.sidebar_scroll->offset.y) / (m.look.tree_row + 1);
    if (row < 0 || row >= static_cast<float>(rows.size()) || m.tree_filter) return g_project->root().string();
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const std::filesystem::path p = g_project->root() / eemacs::core::path_of(project_tree(), i);
    return (project_tree()[i].dir ? p : p.parent_path()).string();
}

void show_in_tree(Model& m, const std::string& file) {
    if (const int at = tree_row_of(m, file); at >= 0) reveal_tree_row(m, at);
}

void focus_files_panel(Model& m) {
    // again: the keys are the file's (the panel stays).  (The key that asks has taken them already, as any
    // key that isn't the panel's does.)
    if (std::exchange(m.tree_released, false) || tree_has_keys(m)) { m.tree_cursor.reset(); return; }
    if (!m.sidebar || m.panel != "files") {
        m.sidebar = true;
        m.panel = "files";
        if (g_engine) g_engine->post("(eemacs-panel-set 'files)");
    }
    if (m.tree_filter) stop_tree_filter(m);
    // on the file being edited, if the tree shows it; else its first row
    const Window* sel = find_window(m.tree, m.selected);
    const auto* shown = m.snapshot && sel ? m.snapshot->window(static_cast<int>(std::to_underlying(sel->id))) : nullptr;
    const auto* buffer = shown ? m.snapshot->buffer(shown->buffer) : nullptr;
    if (visible_tree(m).empty()) return;
    const int at = std::max(0, buffer ? tree_row_of(m, buffer->file) : 0);
    m.tree_cursor = at;
    reveal_tree_row(m, at);
}

bool tree_has_keys(const Model& m) noexcept {
    // (a question the panel asked, "Rename to", "Move to the trash?", has them while it is up)
    return m.tree_cursor && m.sidebar && m.panel == "files" && !m.tree_filter &&
           !(m.snapshot && (m.snapshot->minibuffer || m.snapshot->lisp_menu));
}

bool tree_owns_key(const Model& m, const mayag::KeyEvent& k) noexcept {
    if (!tree_has_keys(m)) return false;
    if (k.mods.ctrl || k.mods.alt || k.mods.super) return false;
    using mayag::Key;
    switch (k.key) {
    case Key::up: case Key::down: case Key::left: case Key::right: case Key::enter: case Key::tab:
    case Key::escape: case Key::home: case Key::end: case Key::f2: case Key::del: case Key::space: return true;
    default: return printable(k);   // its text follows (tree_text)
    }
}

std::optional<Cmd> tree_key(Model& m, const mayag::KeyEvent& k) {
    if (!tree_owns_key(m, k)) return std::nullopt;
    using mayag::Key;
    const auto rows = visible_tree(m);
    const int n = static_cast<int>(rows.size());
    if (n == 0 || k.key == Key::escape) { m.tree_cursor.reset(); return Cmd{}; }
    int& c = *m.tree_cursor;
    c = std::clamp(c, 0, n - 1);
    const auto node = [&](int r) -> const TreeNode& { return project_tree()[static_cast<std::size_t>(rows[static_cast<std::size_t>(r)])]; };
    const auto open = [&](int r) -> bool { return m.tree_open[static_cast<std::size_t>(rows[static_cast<std::size_t>(r)])]; };
    Cmd done;
    switch (k.key) {
    case Key::down: c = std::min(n - 1, c + 1); break;
    case Key::up: c = std::max(0, c - 1); break;
    case Key::home: c = 0; break;
    case Key::end: c = n - 1; break;
    case Key::right:
        if (node(c).dir && !open(c)) activate_tree(m, c);
        else if (node(c).dir && c + 1 < n && node(c + 1).depth > node(c).depth) ++c;
        break;
    case Key::left:
        if (node(c).dir && open(c)) activate_tree(m, c);
        else
            for (int r = c - 1; r >= 0; --r)
                if (node(r).depth < node(c).depth) { c = r; break; }
        break;
    case Key::tab:
        if (node(c).dir) activate_tree(m, c);
        break;
    case Key::enter: {
        const bool file = !node(c).dir;
        activate_tree(m, c);
        if (file) { m.tree_cursor.reset(); return Cmd{}; }   // it opens: the keys are the file's
        break;
    }
    case Key::space: activate_tree(m, c); break;   // a look at it: the keys stay here
    case Key::f2: return tree_do(m, c, TreeAction::rename);    // (it asks: the keys are the question's, then the panel's again)
    case Key::del: return tree_do(m, c, TreeAction::remove);
    default: return Cmd{};   // a letter: tree_text has it
    }
    if (m.tree_cursor) reveal_tree_row(m, *m.tree_cursor);
    return done;
}

std::optional<Cmd> tree_text(Model& m, std::string_view text) {
    if (!tree_has_keys(m)) return std::nullopt;
    const int row = *m.tree_cursor;
    if (text == " ") return Cmd{};   // Space was the key (tree_key)
    if (!beginner(m)) {   // Emacs Mode: the letters its menu shows
        const auto rows = visible_tree(m);
        if (row < 0 || row >= static_cast<int>(rows.size())) return Cmd{};
        const bool dir = project_tree()[static_cast<std::size_t>(rows[static_cast<std::size_t>(row)])].dir;
        if (text == "o" && !dir) { m.tree_cursor.reset(); return tree_do(m, row, TreeAction::open_side); }
        if (text == "w") return tree_do(m, row, TreeAction::copy_path);
        if (text == "R") return tree_do(m, row, TreeAction::rename);
        if (text == "D") return tree_do(m, row, TreeAction::remove);
        if (text == "+" && dir) return tree_do(m, row, TreeAction::new_folder);
        return Cmd{};
    }
    // typing a name finds it: the filter takes what was typed
    m.tree_cursor.reset();
    start_tree_filter(m);
    (void)tree_filter_text(m, text);
    return Cmd{};
}

} // namespace eemacs::app
