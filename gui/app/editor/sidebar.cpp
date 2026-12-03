// eemacs::app — the project panel: a sample project, what's open, what a click does.

#include "editor/backend.hpp"
#include "editor/reduce.hpp"
#include "editor/vcs.hpp"

#include <cctype>
#include <filesystem>

#include <eemacs/core/clipboard.hpp>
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
        branch = g_project->branch();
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
    const auto rows = filtering ? filtered.rows : visible_tree(m);
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const auto i = static_cast<std::size_t>(rows[r]);
        const TreeNode& n = tree[i];
        const Buffer* b = n.dir ? nullptr : buffer_named(m, n.name);
        bool modified = b && b->info.modified;
        if (m.snapshot && !n.dir)   // what Lisp says about its file buffers
            for (const auto& t : m.snapshot->tabs)
                if (t.name == n.name) modified = t.modified;
        const bool marked = menu_for && menu_for->row == static_cast<int>(s.rows.size());
        s.rows.push_back({
            .depth = n.depth,
            .name = std::string(n.name),
            .dir = n.dir,
            .open = n.dir && (filtering || m.tree_open[i]),
            .git = g_project ? git_mark(m, i) : n.git,
            .modified = modified,
            .current = !n.dir && sel && sel->buffer.name == n.name,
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

/// core's rows for `row` (empty when it isn't a row).
[[nodiscard]] std::vector<TreeMenuRow> tree_items(const Model& m, int row) {
    const auto rows = visible_tree(m);
    if (row < 0 || row >= static_cast<int>(rows.size())) return {};
    const auto i = static_cast<std::size_t>(rows[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    return eemacs::core::tree_menu({.name = n.name,
                                    .dir = n.dir,
                                    .open = n.dir && m.tree_open[i],
                                    .emacs = !beginner(m),
                                    .mac = m.keymap == mayag::Keymap::mac});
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
    const auto i = static_cast<std::size_t>(visible_tree(m)[static_cast<std::size_t>(row)]);
    const TreeNode& n = project_tree()[i];
    const std::string path = eemacs::core::path_of(project_tree(), i);
    // the engine: the file system is real; each action is a Lisp command
    if (on_engine(m) && g_engine && g_project) {
        const std::string abs = (g_project->root() / path).string();
        const std::string dir = n.dir ? abs : std::filesystem::path(abs).parent_path().string();
        const auto q = [](std::string_view s) { return eemacs::core::mouse::lisp_str(s); };
        const auto call = [&](std::string_view fn, const std::string& arg) {
            g_engine->post("(progn (when (active-minibuffer-window) (abort-minibuffers)) (" + std::string(fn) + " " + q(arg) + "))");
        };
        switch (*action) {
        case TreeAction::new_file: call("eemacs-panel-new-file", dir + "/"); return {};
        case TreeAction::new_folder: call("eemacs-panel-new-folder", dir + "/"); return {};
        case TreeAction::rename: call("eemacs-panel-rename-file", abs); return {};
        case TreeAction::remove: call("eemacs-panel-delete-file", abs); return {};
        case TreeAction::reveal: call("eemacs-panel-reveal-file", abs); return {};
        case TreeAction::open: call("eemacs-open-from-panel", abs); return {};
        case TreeAction::copy_path:
            message(m, beginner(m) ? "Copied " + abs : "Copied to kill ring: " + abs, echo::Severity::success);
            return mayag::WriteClipboard{abs};
        case TreeAction::copy_relative:
            message(m, "Copied " + path, echo::Severity::success);
            return mayag::WriteClipboard{path};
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
    case TreeAction::toggle: m.tree_open[i] = !m.tree_open[i]; break;
    case TreeAction::collapse_all: std::ranges::fill(m.tree_open, false); break;
    default: break;
    }
    return {};
}

} // namespace eemacs::app
