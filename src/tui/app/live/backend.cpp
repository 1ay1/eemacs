// live — snapshots in, keys / wheel / clicks / frame size out (live.hpp).

#include "live/live.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include <maya/core/hit.hpp>
#include <maya/device/theme_canvas.hpp>

#include <eemacs/core/remote.hpp>
#include <eemacs/core/frame_plan.hpp>
#include <eemacs/core/faces_setup.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/themes.hpp>
#include <eemacs/core/git.hpp>
#include <eemacs/core/line_scroll.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/palette.hpp>
#include <eemacs/core/welcome.hpp>

#include <cstdlib>
#include <cstring>

#include <mutex>
#include <set>
#include <thread>

namespace live {

namespace {

using eemacs::core::BufferView;
using P = eemacs::core::MinibufferPlace;

[[nodiscard]] Pos pos_of(eemacs::core::TextPos p) noexcept { return {p.line, p.col}; }

[[nodiscard]] WindowId wid(int id) noexcept { return WindowId{static_cast<std::uint16_t>(id)}; }

/// The naming a terminal speaks in: the PC's, Zed's keys when Lisp is a beginner's.
[[nodiscard]] eemacs::core::Naming naming_of(const eemacs::core::Snapshot& s) noexcept {
    using eemacs::core::Profile;
    auto n = eemacs::core::naming(s.beginner ? Profile::beginner : Profile::emacs, false, false);
    n.zed_keys = s.beginner;
    return n;
}

/// The start page (core::welcome), with recentf's files under RECENT.
[[nodiscard]] Page welcome_page(const eemacs::core::Snapshot& s, WindowId id) {
    const auto wc = eemacs::core::welcome(naming_of(s), true);
    Page p{.window = id, .tagline = wc.tagline};
    // nerd-font icons, like the rest of the terminal chrome: search, file, files, folder, gear, server
    const std::string_view icons[] = {glyph::search, "\uf15b", "\uf0c5", "\uf07c", "\uf013", "\uf233"};
    for (std::size_t i = 0; i < wc.rows.size(); ++i)
        p.actions.push_back({std::string(icons[i % std::size(icons)]), wc.rows[i].title, wc.rows[i].summary, wc.rows[i].keys});
    p.actions.push_back({});   // the footer link's slot
    for (const auto& f : s.recent) {
        const std::filesystem::path fp(f);
        std::string where = fp.parent_path().string();
        if (g_project) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(fp.parent_path(), g_project->root(), ec);
            if (!ec && !rel.native().starts_with("..")) where = rel == "." ? g_project->name() : rel.string();
        }
        if (const char* home = std::getenv("HOME"); home && where.starts_with(home)) where = "~" + where.substr(std::strlen(home));
        p.recent.push_back({fp.filename().string(), where});
        if (p.recent.size() >= 8) break;
    }
    p.footer = wc.footer;
    p.footer_link = wc.footer_link;
    return p;
}

/// The menu bar's menus: Emacs's stock ones (as `emacs -nw` shows them),
/// then those Lisp adds (a mode's, a package's) before Help. Lisp opens each.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> menu_bar_menus(const eemacs::core::Snapshot& s) {
    std::vector<std::pair<std::string, std::string>> out{
        {"file", "File"}, {"edit", "Edit"}, {"options", "Options"}, {"buffer", "Buffers"}, {"tools", "Tools"}};
    if (s.beginner)   // plain ones, the window's (eemacs--plain-menus)
        out = {{"plain-file", "File"}, {"plain-edit", "Edit"}, {"plain-view", "View"}, {"plain-go", "Go"}, {"plain-tools", "Tools"}};
    for (const auto& e : s.menu_bar_extras) out.push_back(e);
    out.emplace_back("help-menu", "Help");
    return out;
}

/// The panel's tree for the project as it was last read: a folder that was
/// open stays open across a re-read; the selected pane's file is lit.
void sync_tree(Model& m, const eemacs::core::Snapshot& s) {
    if (!g_project) return;
    if (m.tree_project != g_project) {
        const auto now = g_project->tree();
        std::vector<bool> open = eemacs::core::initial_open(now);
        if (m.tree_project) {
            std::set<std::string> was;
            const auto old = m.tree_project->tree();
            for (std::size_t i = 0; i < old.size() && i < m.tree_open.size(); ++i)
                if (old[i].dir && m.tree_open[i]) was.insert(eemacs::core::path_of(old, i));
            for (std::size_t i = 0; i < now.size() && i < open.size(); ++i)
                if (now[i].dir) open[i] = was.contains(eemacs::core::path_of(now, i));
        }
        m.tree_open = std::move(open);
        m.tree_project = g_project;
        m.tree_rows = eemacs::core::visible_rows(now, m.tree_open);
        m.shown_file = "\x01";   // (its node is looked up again)
    }
    const auto* v = s.window(s.selected);
    const auto* b = v ? s.buffer(v->buffer) : nullptr;
    if (b && !s.minibuffer && b->file != m.shown_file) {
        m.shown_file = b->file;
        m.shown_node = b->file.empty() ? std::nullopt : g_project->find(b->file);
        if (m.shown_node) {   // the file is shown in the tree: its folders open, its row on screen
            const auto tree = g_project->tree();
            bool opened = false;
            int depth = tree[*m.shown_node].depth;
            for (std::size_t i = *m.shown_node; i-- > 0 && depth > 0;)
                if (tree[i].dir && tree[i].depth < depth) {
                    depth = tree[i].depth;
                    if (i < m.tree_open.size() && !m.tree_open[i]) m.tree_open[i] = opened = true;
                }
            if (opened) m.tree_rows = eemacs::core::visible_rows(tree, m.tree_open);
            const auto at = std::ranges::find(m.tree_rows, static_cast<int>(*m.shown_node));
            if (at != m.tree_rows.end()) {
                const int row = static_cast<int>(at - m.tree_rows.begin()), room = m.lines > 8 ? m.lines - 5 : 20;
                if (row < m.sidebar_top) m.sidebar_top = row;
                else if (row >= m.sidebar_top + room) m.sidebar_top = row - room + 1;
            }
        }
    }
}

/// The project panel: the rows on screen, from `sidebar_top`.
[[nodiscard]] Sidebar sidebar_of(const Model& m) {
    Sidebar sb{.width = std::clamp(m.cols / 5, 24, 34)};
    for (const char c : g_project->name()) sb.title += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    if (m.vc) {
        std::lock_guard lk(m.vc->mu);
        sb.branch = m.vc->branch;
    }
    std::set<std::string> unsaved;
    if (m.snapshot)
        for (const auto& b : m.snapshot->all_buffers)
            if (b.modified && !b.file.empty()) unsaved.insert(b.file);
    const auto tree = g_project->tree();
    // filtering: the files whose names match, under their folders, the matched letters lit
    const bool filtering = m.tree_filter && !m.tree_filter->query.empty();
    const auto filtered = filtering ? eemacs::core::filter_tree(tree, m.tree_filter->query) : eemacs::core::TreeFilter{};
    if (m.tree_filter) {
        sb.filter = Sidebar::Filter{.query = m.tree_filter->query,
                                    .count = filtering ? eemacs::core::filter_count(filtered.files, m.snapshot && m.snapshot->beginner)
                                                       : std::string(),
                                    .typing = m.tree_filter->typing};
        if (filtering && filtered.files > 0) sb.cursor = m.tree_filter->cursor - m.sidebar_top;
    }
    const std::vector<int>& rows = filtering ? filtered.rows : m.tree_rows;
    const std::size_t first = static_cast<std::size_t>(std::max(0, m.sidebar_top));
    for (std::size_t r = first; r < rows.size() && r < first + static_cast<std::size_t>(std::max(1, m.lines)); ++r) {
        const auto i = static_cast<std::size_t>(rows[r]);
        if (i >= tree.size()) break;
        const auto& n = tree[i];
        sb.rows.push_back({.depth = n.depth, .name = std::string(n.name), .dir = n.dir,
                           .open = n.dir && (filtering || (i < m.tree_open.size() && m.tree_open[i])), .git = n.git,
                           .modified = !n.dir && !unsaved.empty() && unsaved.contains(g_project->absolute(i).string()),
                           .current = m.shown_node == i,
                           .matches = filtering && r < filtered.matches.size() ? filtered.matches[r] : std::vector<int>{}});
    }
    return sb;
}

/// The nodes on the panel's rows: the filter's while one is typed, else the tree's.
[[nodiscard]] std::vector<int> panel_rows(const Model& m) {
    if (m.tree_filter && !m.tree_filter->query.empty() && g_project)
        return eemacs::core::filter_tree(g_project->tree(), m.tree_filter->query).rows;
    return m.tree_rows;
}

/// A row of the panel is chosen: a folder opens or closes, a file opens.
void activate_row(Model& m, std::size_t r) {
    if (!g_project || m.tree_project != g_project) return;
    const auto rows = panel_rows(m);
    if (r >= rows.size()) return;
    const auto i = static_cast<std::size_t>(rows[r]);
    const auto tree = g_project->tree();
    if (i >= tree.size()) return;
    if (!tree[i].dir) {
        g_engine->post("(find-file " + eemacs::core::mouse::lisp_str(g_project->absolute(i).string()) + ")");
        return;
    }
    if (m.tree_filter && !m.tree_filter->query.empty()) return;   // (folders stay open while filtering)
    if (i < m.tree_open.size()) m.tree_open[i] = !m.tree_open[i];
    m.tree_rows = eemacs::core::visible_rows(tree, m.tree_open);
    m.sidebar_top = std::clamp(m.sidebar_top, 0, std::max(0, static_cast<int>(m.tree_rows.size()) - 1));
}

/// A key while the panel's filter has them. Letters narrow it, the arrows move
/// over the files it left, Enter opens the one they are on, Escape ends it.
void tree_filter_key(Model& m, const maya::KeyEvent& k) {
    auto& f = *m.tree_filter;
    const auto stop = [&] { m.tree_filter.reset(); m.sidebar_top = 0; };
    const auto refilter = [&] {   // the strongest match gets the keyboard row, and the panel scrolls to it
        const auto r = eemacs::core::filter_tree(g_project->tree(), f.query);
        f.cursor = r.best ? static_cast<int>(*r.best) : 0;
        m.sidebar_top = std::max(0, f.cursor - 8);
    };
    const auto* sk = std::get_if<maya::SpecialKey>(&k.key);
    const auto* ck = std::get_if<maya::CharKey>(&k.key);
    using S = maya::SpecialKey;
    if ((sk && *sk == S::Escape) || (ck && (ck->codepoint == 0x07 || (k.mods.ctrl && (ck->codepoint | 0x20) == U'g')))) { stop(); return; }
    if (sk && *sk == S::Backspace) {
        if (f.query.empty()) { stop(); return; }
        std::size_t cut = f.query.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(f.query[cut]) & 0xC0) == 0x80) --cut;
        f.query.erase(cut);
        refilter();
        return;
    }
    if (sk && (*sk == S::Down || *sk == S::Up)) {   // over the files (folders are where they are)
        const auto rows = panel_rows(m);
        const auto tree = g_project->tree();
        const int d = *sk == S::Down ? 1 : -1;
        for (int i = f.cursor + d; i >= 0 && i < static_cast<int>(rows.size()); i += d)
            if (!tree[static_cast<std::size_t>(rows[static_cast<std::size_t>(i)])].dir) { f.cursor = i; break; }
        m.sidebar_top = std::clamp(m.sidebar_top, std::max(0, f.cursor - std::max(3, m.lines - 8)), std::max(0, f.cursor));
        return;
    }
    if (sk && *sk == S::Enter) {
        if (f.query.empty()) { stop(); return; }
        const int row = f.cursor;
        f.typing = false;   // the filter stays up; the keys go back to the file
        activate_row(m, static_cast<std::size_t>(std::max(0, row)));
        return;
    }
    if (ck && !k.mods.ctrl && !k.mods.alt && ck->codepoint >= 0x20 && ck->codepoint != 0x7F) {
        const char32_t c = ck->codepoint;   // (UTF-8, as file names are)
        if (c < 0x80) f.query += static_cast<char>(c);
        else if (c < 0x800) { f.query += static_cast<char>(0xC0 | (c >> 6)); f.query += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            f.query += static_cast<char>(0xE0 | (c >> 12));
            f.query += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            f.query += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            f.query += static_cast<char>(0xF0 | (c >> 18));
            f.query += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            f.query += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            f.query += static_cast<char>(0x80 | (c & 0x3F));
        }
        refilter();
    }
}

/// A completion's kind as the popup draws it (eglot's :company-kind names).
[[nodiscard]] CompletionKind kind_of(std::string_view k) noexcept {
    using K = CompletionKind;
    if (k == "function" || k == "method" || k == "constructor" || k == "macro") return K::function;
    if (k == "variable" || k == "constant" || k == "value" || k == "reference") return K::variable;
    if (k == "class" || k == "interface" || k == "struct" || k == "enum" || k == "type-parameter" || k == "type") return K::type;
    if (k == "keyword" || k == "operator") return K::keyword;
    if (k == "snippet") return K::snippet;
    if (k == "field" || k == "property" || k == "enum-member" || k == "event") return K::field;
    if (k == "module" || k == "file" || k == "folder" || k == "unit") return K::module;
    return K::text;
}

/// How many characters of `label` the typed letters are the start of (any case).
[[nodiscard]] int typed_prefix(std::string_view label, std::string_view typed) noexcept {
    if (typed.empty() || typed.size() > label.size()) return 0;
    for (std::size_t i = 0; i < typed.size(); ++i) {
        const auto a = static_cast<unsigned char>(label[i]), b = static_cast<unsigned char>(typed[i]);
        if (a >= 0x80 || b >= 0x80 || (a | 0x20) != (b | 0x20)) return 0;
    }
    return static_cast<int>(typed.size());
}

/// Words as a card's lines: each line of `text` wrapped, at most `most` of them.
[[nodiscard]] std::vector<std::string> card_lines(std::string_view text, int cols, std::size_t most) {
    std::vector<std::string> out;
    while (!text.empty() && out.size() < most) {
        const auto nl = text.find('\n');
        const std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (line.empty()) { if (!out.empty() && !out.back().empty()) out.emplace_back(); continue; }
        for (auto& w : wrap_words(line, cols)) {
            if (out.size() >= most) break;
            out.push_back(std::move(w));
        }
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    if (!text.empty() && !out.empty()) out.back() += " \u2026";
    return out;
}

/// A card of words: `text`'s lines wrapped to `cols`, at most `most` of them; a first line
/// that stands alone (a signature over its description) is the card's title.
[[nodiscard]] Tooltip card(std::string_view text, int cols, std::size_t most) {
    Tooltip t{.body = card_lines(text, cols, most), .max_width = cols + 4};
    if (t.body.size() > 2 && t.body[1].empty()) {
        t.title = std::move(t.body[0]);
        t.body.erase(t.body.begin(), t.body.begin() + 2);
    }
    return t;
}

/// Snapshot → widget tree: the GUI's Build, for terminal widgets.
struct Build {
    Model&                        m;
    const eemacs::core::Snapshot& s;
    const WindowNode&             old;
    std::uint16_t                 next_split = 1;

    [[nodiscard]] WindowNode node(const eemacs::core::Layout& l) {
        if (l.kind == eemacs::core::Layout::Kind::window) return WindowNode{window(l.window)};
        Split sp;
        sp.id = SplitId{next_split++};
        sp.axis = l.kind == eemacs::core::Layout::Kind::side_by_side ? Axis::row : Axis::column;
        for (const auto& k : l.kids) sp.children.push_back(node(k));
        // Lisp's proportions until a divider is dragged (core decides; one row
        // of native chrome per stacked window: the breadcrumbs)
        auto lisp = eemacs::core::lisp_split_weights(l, 1.0f);
        const auto key = std::to_underlying(sp.id);
        const Split* prev = find_split(const_cast<WindowNode&>(old), sp.id);
        const bool same_shape = prev && prev->children.size() == sp.children.size() && m.lisp_weights.contains(key);
        sp.weights = eemacs::core::choose_split_weights(lisp, same_shape ? &m.lisp_weights[key] : nullptr,
                                                        same_shape ? &prev->weights : nullptr);
        m.lisp_weights[key] = std::move(lisp);
        return WindowNode{std::move(sp)};
    }

    [[nodiscard]] Window window(int id) {
        const Window* prev = find_window(old, wid(id));
        Window w = prev ? *prev : Window{};
        w.id = wid(id);
        w.number = id;
        w.selected = id == s.selected;
        w.keys = !s.minibuffer;   // (a prompt's field has the caret then)
        const auto* v = s.window(id);
        const auto* b = v ? s.buffer(v->buffer) : nullptr;
        if (!v || !b) return w;
        const bool same_buffer = prev && prev->buffer.name == b->name;
        const auto plan = eemacs::core::plan_window(*v, b, g_project ? g_project->root() : std::filesystem::path());
        w.buffer = BufferInfo{};
        w.buffer.name = b->name;
        w.buffer.modified = b->modified;
        w.buffer.readonly = b->read_only;
        w.buffer.major_mode = b->mode;
        w.buffer.encoding = b->encoding;
        w.buffer.eol = static_cast<Eol>(b->eol);
        w.buffer.dirs = plan.dirs;
        {
            auto txt = std::make_shared<Text>(*Text::of(b->doc));
            txt->faces = s.faces;   // faces Lisp named in the runs
            w.vp.text = std::move(txt);
        }
        w.preview_offer = b->offer;
        w.tabs.reset();
        // the files open in this pane, as tabs
        const auto strip = [&](const auto& tabs) {
            if (tabs.empty() || tabs.size() > 250) return;
            std::vector<TabLine::Tab> out;
            int current = -1;
            for (std::size_t i = 0; i < tabs.size(); ++i) {
                if (tabs[i].name == b->name) current = static_cast<int>(i);
                // a beginner's terminal reads "Terminal", as in the window ("*Terminal*" is Emacs's name for its buffer)
                const std::string_view nm = tabs[i].name;
                const bool term = s.beginner && nm.starts_with("*Terminal") && nm.ends_with("*");
                out.push_back({tabs[i].name, tabs[i].modified, term ? std::string(nm.substr(1, nm.size() - 2)) : std::string()});
            }
            if (current < 0) return;
            w.tabs = std::move(out);
            w.current_tab = current;
        };
        if (!plan.utility) {
            if (!v->tabs.empty()) strip(v->tabs);
            else strip(s.tabs);
        }
        // (a terminal has no folder › file to show over it, and a preview's tab says what it is of)
        w.header_line = !plan.page && !plan.utility && !(s.beginner && (b->name.starts_with("*Terminal") || b->name.starts_with("Preview: ")));
        w.mode_line = !plan.utility;
        w.app_buffer = plan.app;
        w.utility = plan.utility;
        w.no_trailing = !plan.trailing;
        w.display = g_display;   // Settings' choices (a page it showed before changed its own)
        if (plan.page) {
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
        }
        w.page.reset();
        if (b->name == "Welcome") w.page = welcome_page(s, w.id);
        if (!b->preview) w.document.reset();
        else if (!same_buffer || !w.document) {
            w.document = std::make_shared<DocState>();
            // in the place of its text: it opens where that was
            if (prev && b->name == "Preview: " + prev->buffer.name) w.document->go_to_line(prev->vp.top);
        }
        {
            using N = BufferView::Numbers;
            using C = BufferView::Cursor;
            w.lisp_numbers.reset();
            if (plan.numbers)
                w.lisp_numbers = *plan.numbers == N::off ? LineNumbers::off
                               : *plan.numbers == N::relative ? LineNumbers::relative : LineNumbers::absolute;
            w.caret.reset();
            if (plan.cursor != C::frontend)
                w.caret = plan.cursor == C::none ? Display::Caret::none : plan.cursor == C::bar ? Display::Caret::bar
                        : plan.cursor == C::underline ? Display::Caret::underline : Display::Caret::block;
        }
        const Pos point = pos_of(v->point);
        const bool moved = !same_buffer || prev->vp.point != point;
        w.vp.point = point;
        if (v->mark) w.vp.mark = pos_of(*v->mark);
        else w.vp.mark.reset();
        w.vp.decorations = Overlays(v->overlays);
        w.vp.display = v->display;   // folds, display strings, overlay strings
        if (!same_buffer) {          // a new buffer here: start at Lisp's window-start
            w.vp.top = v->start_line;
            w.vp.hscroll = 0;
        }
        const bool scrolled = same_buffer && w.vp.scrolled != v->scrolled;   // C-v, C-l: the view is Lisp's
        w.vp.scrolled = v->scrolled;
        if (moved || scrolled) {   // follow point, not the wheel: the same rule as the GUI (core)
            const auto r = maya::hit_rect(encode(target::TextArea{w.id}));
            const int rows = r ? r->h : 20;
            eemacs::core::LineScroll ls{.top = w.vp.top};
            if (scrolled) ls.to(v->start_line, w.vp.text->line_count());
            const bool in_view = point.line >= ls.top && point.line < ls.top + rows;
            if (moved && !(scrolled && in_view)) ls.reveal(point.line, rows, w.vp.text->line_count());
            w.vp.top = ls.top;
            // a document has no cursor to follow, but a search or a scrolling command moved the view
            // (not when its text was written again: point went to the start of it then)
            if (w.document && same_buffer && prev->vp.text->doc.same(w.vp.text->doc)) {
                if (scrolled) w.document->go_to_line(v->start_line);
                else w.document->reveal(point.line);
            }
        }
        w.lisp_mode_line = v->mode_line;   // customized formats: Lisp's own lines
        w.lisp_header_line = v->header_line;
        w.lisp_tab_line = v->tab_line;
        w.faces = s.faces;
        table_open(m, w, *b, prev);
        picture_open(m, w, *b);
        media_open(w, *b);
        w.vp.diagnostics.clear();
        w.buffer.diagnostics = {};
        for (const auto& d : b->diagnostics) {
            using DS = eemacs::core::DiagnosticView::Severity;
            const auto sev = d.severity == DS::error ? Severity::error : d.severity == DS::warning ? Severity::warning : Severity::note;
            Range r{pos_of(d.beg), pos_of(d.end)};
            if (r.end == r.beg) r.end.col = r.beg.col + 1;
            w.vp.diagnostics.push_back({r, sev, d.message});
            auto& n = w.buffer.diagnostics;
            (sev == Severity::error ? n.errors : sev == Severity::warning ? n.warnings : n.notes)++;
        }
        if (b->lsp) w.buffer.minor_modes = {"Eglot"};
        // git: the branch (in the project) and the change bars, as the GUI does
        w.vp.fringe.clear();
        if (m.vc) {
            std::lock_guard lk(m.vc->mu);
            if (plan.in_project) w.buffer.vc_branch = m.vc->branch;
            if (!plan.page && !b->file.empty())
                for (const auto& c : m.vc->bars.of(b->file, w.vp.text->doc))
                    w.vp.fringe.push_back({c.line, c.kind == eemacs::core::ChangeKind::added      ? FringeMark::added
                                                 : c.kind == eemacs::core::ChangeKind::modified ? FringeMark::modified
                                                                                                : FringeMark::removed});
        }
        return w;
    }
};

[[nodiscard]] EchoState echo_of(const eemacs::core::Snapshot& s) {
    if (s.minibuffer) {
        const auto& mb = *s.minibuffer;
        switch (eemacs::core::minibuffer_place(s)) {
            case P::child_frame:
            case P::hidden:      return echo::Idle{};
            case P::echo_lines:  return echo::Lines{mb.lines, s.faces, mb.cursor_line, mb.cursor_col};
            default: break;
        }
        echo::Prompt p{.minibuffer = Minibuffer{.prompt = mb.prompt, .input = mb.input, .cursor = mb.cursor}};
        if (mb.completing) {
            p.minibuffer.count = std::to_string(mb.total ? mb.selected + 1 : 0) + "/" + std::to_string(mb.total);
            Completions c{.selected = std::max(0, mb.selected - mb.offset), .offset = 0,
                          .rows = static_cast<int>(mb.rows.size())};
            for (const auto& r : mb.rows) c.candidates.push_back({r.text, r.annotation, std::nullopt, r.matches});
            if (!c.candidates.empty()) p.completions = std::move(c);
        }
        // (a beginner finds in the file: Emacs's word for it is its own)
        if (s.find && s.beginner && p.minibuffer.prompt.find("search") != std::string::npos)
            p.minibuffer.prompt = s.find->replace ? "Find and replace: " : s.find->failing ? "Find (not found): " : "Find: ";
        return p;
    }
    // a beginner finding in the file: what is looked for and how many there are, in the window's
    // words (Emacs's line: "1/4 Failing I-search: def")
    if (s.find && s.beginner && !s.find->asking) {
        const auto& f = *s.find;
        std::string line = "Find: " + f.query;
        if (!f.query.empty())
            line += f.total > 0 ? "   " + std::to_string(std::max(1, f.current)) + " of " + std::to_string(f.total)
                                : "   " + (f.note.empty() ? std::string("no results") : f.note);
        if (f.replace) line += "   \u2192 replace with: " + *f.replace + "   (Tab: the other field, Enter: replace, Esc: done)";
        else if (f.query.empty()) line += "  (type what to find; Enter: next, Esc: done)";
        return echo::Message{echo::Severity::info, std::move(line)};
    }
    if (s.echo.empty()) return echo::Idle{};
    return echo::Message{echo::Severity::info, s.echo};
}

/// UTF-8 of one code point.
[[nodiscard]] std::string utf8(char32_t c) {
    std::string o;
    if (c < 0x80) o += static_cast<char>(c);
    else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) {
        o += static_cast<char>(0xE0 | (c >> 12));
        o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        o += static_cast<char>(0xF0 | (c >> 18));
        o += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (c & 0x3F));
    }
    return o;
}

[[nodiscard]] std::optional<eemacs::core::NamedKey> named_of(maya::SpecialKey k) noexcept {
    using S = maya::SpecialKey;
    using N = eemacs::core::NamedKey;
    switch (k) {
        case S::Up: return N::up;          case S::Down: return N::down;
        case S::Left: return N::left;      case S::Right: return N::right;
        case S::Home: return N::home;      case S::End: return N::end;
        case S::PageUp: return N::page_up; case S::PageDown: return N::page_down;
        case S::Tab: return N::tab;        case S::BackTab: return N::backtab;
        case S::Backspace: return N::backspace; case S::Delete: return N::del;
        case S::Insert: return N::insert;  case S::Enter: return N::ret;
        case S::Escape: return N::escape;
        default: break;
    }
    const int f = static_cast<int>(k) - static_cast<int>(S::F1);
    if (f >= 0 && f < 12) return static_cast<N>(static_cast<int>(N::f1) + f);
    return std::nullopt;
}

std::optional<Palette> palette_of(const eemacs::core::Snapshot& s) {
    if (!s.beginner || !s.minibuffer || !s.minibuffer->completing ||
        eemacs::core::minibuffer_place(s) == P::child_frame)
        return std::nullopt;
    const auto& mb = *s.minibuffer;
    // a terminal names keys the PC way; Lisp's eemacs-zed-mode has Zed's keys on
    const auto n = naming_of(s);
    const auto words = eemacs::core::palette_text_for(mb.category);
    Palette p{.input = mb.input,
              .cursor = mb.cursor,
              .placeholder = words.placeholder.empty() ? eemacs::core::prompt_placeholder(mb.prompt)
                                                       : std::string(words.placeholder),
              .count = eemacs::core::result_count(mb.total),
              .hint = std::string(words.hint),
              .keys_hint = eemacs::core::palette_keys(words.action),
              .list = Completions{.selected = std::max(0, mb.selected - mb.offset), .offset = 0, .rows = 9}};
    for (auto& r : eemacs::core::palette_rows(mb, n))
        p.list.candidates.push_back(Candidate{.text = std::move(r.text), .annotation = std::move(r.annotation),
                                              .group = std::move(r.group), .matches = std::move(r.matches),
                                              .keys = std::move(r.keys)});
    int lines = 0;   // (a group's title takes one)
    for (const Candidate* was = nullptr; const auto& c : p.list.candidates) {
        lines += c.group && (!was || was->group != c.group) ? 2 : 1;
        was = &c;
    }
    p.list.rows = std::clamp(lines, 1, 9);
    return p;
}

} // namespace

/// Lisp asked the frame for something of its own (`eemacs--run-in-frontend'):
/// "display SYMBOL=INDEX ...", the Settings page's choices the frame draws.
void frontend_asked(std::string_view what) {
    if (what.starts_with("project ")) {   // Open Folder: the tree is read off this thread (rescan_project)
        g_project = std::make_shared<const eemacs::core::Project>(eemacs::core::Project::unread(std::string(what.substr(8))));
        return;
    }
    if (what.starts_with("keys ")) { eemacs::core::set_own_keys(what.substr(5)); return; }
    if (!what.starts_with("display")) return;
    what.remove_prefix(7);
    std::optional<int> guide_on, guide_at;
    while (!what.empty()) {
        while (!what.empty() && what.front() == ' ') what.remove_prefix(1);
        const auto end = what.find(' ');
        const std::string_view pair = what.substr(0, end);
        what = end == std::string_view::npos ? std::string_view{} : what.substr(end);
        const auto eq = pair.find('=');
        if (eq == std::string_view::npos || eq + 1 >= pair.size()) continue;
        const std::string_view key = pair.substr(0, eq);
        const int v = pair[eq + 1] - '0';
        if (key == "display-line-numbers-type")
            g_display.numbers = v == 0 ? LineNumbers::relative : v == 1 ? LineNumbers::absolute : LineNumbers::off;
        else if (key == "global-hl-line-mode") g_display.hl_line = v != 0;
        else if (key == "show-trailing-whitespace") g_display.trailing_whitespace = v != 0;
        else if (key == "scroll-bar-mode") g_display.scroll_bar = v != 0;
        else if (key == "eemacs-inline-problems") g_display.sideline = v != 0;
        else if (key == "cursor-type") {
            g_display.caret = v == 1 ? Display::Caret::bar : v == 2 ? Display::Caret::underline : Display::Caret::block;
            g_caret.shape = v == 1 ? CaretShape::bar : v == 2 ? CaretShape::underline : CaretShape::block;
        }
        else if (key == "eemacs-cursor-blink") g_caret.blink = v != 0;
        else if (key == "global-display-fill-column-indicator-mode") guide_on = v;
        else if (key == "fill-column") guide_at = v;
    }
    static int column = 80;
    constexpr int cols[] = {72, 80, 100, 120};
    if (guide_at) column = cols[std::clamp(*guide_at, 0, 3)];
    if (guide_on ? *guide_on != 0 : g_display.fill_column.has_value()) g_display.fill_column = column;
    else g_display.fill_column.reset();
}

void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> snap) {
    if (!snap) return;
    if (!m.snapshot && g_engine) g_engine->post("(eemacs-settings--publish)");   // the saved choices, once
    if (snap->frontend_requests != m.frontend_requests) {
        m.frontend_requests = snap->frontend_requests;
        frontend_asked(snap->frontend_command);
    }
    // the theme Lisp has enabled is the terminal's: a catalogue theme by its
    // name, any other (a package's, Emacs's own) from its faces
    if (snap->faces && (!m.snapshot || m.snapshot->faces != snap->faces)) {
        static maya::Theme derived;   // app_set_theme copies; this only has to outlive the call
        static std::string shown = "\x01";
        const auto& fs = *snap->faces;
        if (fs.stock) {
            static bool asked = false;   // once: the saved theme, else the house one
            if (!asked && g_engine) g_engine->post("(eemacs--tui-start-theme)");
            asked = true;
        } else if (const auto* e = themes::find(fs.theme)) {
            if (shown != fs.theme) maya::app_set_theme(*e->theme);
        } else {
            derived = themes::of_faces(fs, themes::fallback());
            maya::app_set_theme(derived);
        }
        shown = fs.stock ? std::string("\x01") : fs.theme;
    }
    m.snapshot = snap;
    const auto& s = *snap;
    // the project panel: Lisp flips it (Ctrl+B), and says when the folder's files changed
    if (!m.sidebar) {
        m.sidebar = s.beginner;
        m.panel_toggles = s.panel_toggles;
        m.files_changed = s.files_changed;
    }
    if (s.panel_toggles != m.panel_toggles) {
        m.panel_toggles = s.panel_toggles;
        m.sidebar = !*m.sidebar;
    }
    if (s.files_changed != m.files_changed) {
        m.files_changed = s.files_changed;
        rescan_project(m);
    }
    {
        std::lock_guard lk(m.scan->mu);
        // (a scan that ends after another folder was opened is that of the last one)
        if (auto done = std::exchange(m.scan->done, nullptr); done && done->read() && (!g_project || done->root() == g_project->root())) {
            g_project = std::move(done);
            refresh_vc(m, true);
        }
    }
    sync_tree(m, s);
    const WindowNode old = m.tree;
    Build b{m, s, old};
    m.tree = b.node(s.layout);
    // child frames: bare windows floating at a cell of their anchor's text
    m.child_frames.clear();
    for (const auto& cf : s.child_frames) {
        ChildFrame c{.anchor = wid(cf.anchor), .dx = cf.dx, .dy = cf.dy, .width = cf.width, .height = cf.height};
        if (s.minibuffer && s.minibuffer->shown_in == cf.window && !s.minibuffer->lines.empty() &&
            eemacs::core::minibuffer_place(s) == P::child_frame) {
            c.lines = echo::Lines{s.minibuffer->lines, s.faces, s.minibuffer->cursor_line, s.minibuffer->cursor_col};
        } else {
            Window w = b.window(cf.window);
            w.tabs.reset();
            w.header_line = w.mode_line = false;
            w.lisp_mode_line.reset();
            w.lisp_header_line.reset();
            w.lisp_tab_line.reset();
            w.utility = true;   // no gutter, guides, scroll bar or cursor
            w.selected = false;
            c.window = std::move(w);
        }
        m.child_frames.push_back(std::move(c));
    }
    m.echo = palette_of(s) ? EchoState{echo::Idle{}} : echo_of(s);   // a beginner's palette floats instead
}

std::string faces_lisp() {
    const auto dir = eemacs::core::theme_dir() / "terminal";
    std::string lisp = "(progn (setq eemacs--tui-pictures t eemacs-native-player t) " +
                       eemacs::core::faces_setup_lisp(eemacs::core::write_theme_files(dir) ? dir : std::filesystem::path{}) +
                       " (setq eemacs--tui-themes '(";
    for (const auto& e : themes::all())
        if (const auto* s = eemacs::core::theme_spec(e.name))
            lisp += "(" + eemacs::core::mouse::lisp_str(std::string(s->title)) + " . " +
                    eemacs::core::mouse::lisp_str(std::string(s->name)) + ") ";
    lisp += ")) (setq eemacs--tui-settings '(";
    // the settings a terminal offers, for Lisp's Settings page (eemacs-settings.el)
    const auto str = [](std::string_view s) { return eemacs::core::mouse::lisp_str(std::string(s)); };
    for (const auto& d : eemacs::core::settings()) {
        if (!d.tui) continue;
        if (d.id == eemacs::core::Setting::cursor_blink) {   // the terminal blinks its cursor: on or off is all there is to say
            lisp += "(" + str(d.tab) + " " + str(d.group) + " " + str(d.title) +
                    " \"The cursor blinks, the way your terminal blinks it.\" " + std::string(d.symbol) +
                    " (\"Off\" \"On\") (nil t) 1 nil) ";
            continue;
        }
        lisp += "(" + str(d.tab) + " " + str(d.group) + " " + str(d.title) + " " + str(d.summary) + " " +
                (d.themes ? std::string("eemacs-theme") : std::string(d.symbol)) + " (";
        for (const auto o : d.options) lisp += str(o) + " ";
        lisp += ") (";
        for (const auto v : d.values) lisp += std::string(v) + " ";
        // (a terminal's line numbers start absolute: Display's own default)
        lisp += ") " + std::to_string(d.id == eemacs::core::Setting::line_numbers ? 1 : d.fallback) + (d.lisp ? " t) " : " nil) ");
    }
    return lisp + ")))";
}

Frame frame(const Model& m) {
    Frame f;
    f.windows.root = m.tree;
    f.echo.state = m.echo;
    if (const auto at = g_project ? eemacs::core::remote::place(g_project->root().string()) : std::nullopt) {
        f.echo.host = std::string(eemacs::core::remote::host_label(at->host));
        const int lisp = m.snapshot ? m.snapshot->host_state : -1;
        f.echo.host_up = lisp == 0 || eemacs::core::remote::state(at->host) == eemacs::core::remote::State::up;
    }
    f.child_frames = m.child_frames;
    // a document beside its text goes where that is scrolled
    for_each_window(f.windows.root, [&](const Window& w) {
        constexpr std::string_view kPreview = "Preview: ";
        if (!w.document || !w.buffer.name.starts_with(kPreview)) return;
        for_each_window(f.windows.root, [&](const Window& o) {
            if (o.document || o.buffer.name != std::string_view(w.buffer.name).substr(kPreview.size())) return;
            const auto r = maya::hit_rect(encode(target::TextArea{o.id}));
            w.document->follow(o.vp.top, r ? r->h : 20, o.vp.text->line_count());
        });
    });
    if (m.snapshot && m.snapshot->workspaces.size() > 1)
        f.tab_bar = TabBar{.tabs = m.snapshot->workspaces, .current = m.snapshot->workspace};
    if (m.sidebar.value_or(false) && g_project && m.tree_project == g_project) f.sidebar = sidebar_of(m);
    if (f.sidebar && m.tree_filter && m.tree_filter->typing && m.cols >= 100)   // (its field has the caret)
        for_each_window(f.windows.root, [](Window& w) { w.keys = false; });
    // beginners: one plain status bar for the frame ("No problems · Ln 4, Col 2 ·
    // main · C++"), as the GUI and Zed have it; a package's own mode line
    // (doom-modeline, a customized mode-line-format) still draws its own
    if (m.snapshot && m.snapshot->beginner)
        for_each_window(f.windows.root, [&](Window& w) {
            w.buffer.major_mode = eemacs::core::friendly_mode(w.buffer.major_mode);
            w.buffer.minor_modes.clear();
            if (w.lisp_mode_line || !w.mode_line) return;
            w.mode_line = false;
            if (w.selected) f.echo.status = FrameStatus{.window = w.id, .buffer = w.buffer, .point = w.vp.point};
        });
    if (m.snapshot) {   // Emacs's menu bar, its menus drawn natively
        MenuBar mb;
        for (const auto& [k, t] : menu_bar_menus(*m.snapshot)) mb.titles.push_back(t);
        if (m.snapshot->lisp_menu) mb.open = m.lisp_menu_title;
        f.menu_bar = std::move(mb);
    }
    // a beginner chooses in the floating palette, as in the GUI (and Zed)
    if (m.snapshot)
        if (auto p = palette_of(*m.snapshot)) {
            p->width = std::min(72, std::max(30, m.cols - 4));
            f.layers.push_back({std::move(*p), anchor::TopCentre{f.menu_bar ? 2 : 1}});
        }
    if (m.snapshot && !m.snapshot->minibuffer && !m.snapshot->lisp_menu) {
        const auto& s = *m.snapshot;
        const auto at_point = Frame::point_cell(f.windows, wid(s.selected));
        // completions as they are typed, under the cursor; what is known of the chosen one beside them
        if (s.popup && !s.popup->rows.empty()) {
            const auto& pv = *s.popup;
            CompletionPopup cp{.selected = std::clamp(pv.selected - pv.offset, 0, static_cast<int>(pv.rows.size()) - 1),
                               .rows = std::min<int>(10, static_cast<int>(pv.rows.size()))};
            for (const auto& r : pv.rows) {
                CompletionItem it{.label = r.text, .kind = kind_of(r.kind), .annotation = r.detail};
                for (int k = 0, n = typed_prefix(r.text, pv.typed); k < n; ++k) it.matches.push_back(k);
                cp.items.push_back(std::move(it));
            }
            const int wide = cp.extent().w;
            f.layers.push_back({std::move(cp), anchor::AtPoint{wid(s.selected)}});
            if (!pv.doc.empty() && at_point && at_point->x + wide + 30 <= m.cols)
                f.layers.push_back({card(pv.doc, std::min(56, m.cols - at_point->x - wide - 4), 10),
                                    anchor::AtCell{Cell{at_point->x + wide + 1, at_point->y}, anchor::Side::below}});
        } else if (s.signature && at_point && s.signature->window == s.selected && !s.signature->text.empty()) {
            // the call being typed: its parameters, over the line
            f.layers.push_back({card(s.signature->text, std::min(72, std::max(20, m.cols - 6)), 4),
                                anchor::AtCell{*at_point, anchor::Side::above}});
        }
        // what is known about the word the pointer rests on (the language server's hover, a docstring)
        if (m.hover && s.hover_doc && !s.popup && !s.hover_doc->text.empty() && s.hover_doc->window == m.hover->window &&
            s.hover_doc->line == m.hover->line + 1 && s.hover_doc->col == m.hover->col)
            for_each_window(f.windows.root, [&](const Window& w) {
                if (std::to_underlying(w.id) != s.hover_doc->window) return;
                const auto rect = maya::hit_rect(encode(target::TextArea{w.id}));
                if (!rect) return;
                const int row = s.hover_doc->line - 1 - w.vp.top, col = s.hover_doc->col - w.vp.hscroll;
                if (row < 0 || row >= rect->h || col < 0 || col >= rect->w) return;
                f.layers.push_back({card(s.hover_doc->text, std::min(64, std::max(20, m.cols - 6)), 14),
                                    anchor::AtCell{Cell{rect->x + col, rect->y + row}, anchor::Side::below}});
            });
    }
    if (m.snapshot && m.snapshot->lisp_menu) {   // Lisp's menu, drawn natively
        std::vector<menu::Entry> entries;
        for (const auto& it : *m.snapshot->lisp_menu) {
            using MI = eemacs::core::Snapshot::MenuItemView;
            if (it.kind == MI::Kind::separator) { entries.push_back(menu::Separator{}); continue; }
            const auto check = it.check == MI::Check::on ? menu::Check::on : it.check == MI::Check::off ? menu::Check::off
                             : it.check == MI::Check::radio_on ? menu::Check::radio_on
                             : it.check == MI::Check::radio_off ? menu::Check::radio_off : menu::Check::none;
            entries.push_back(menu::Item{.label = it.label,
                                         .keys = m.snapshot->beginner ? eemacs::core::pretty_keys(it.keys, eemacs::core::KeyStyle::pc) : it.keys,
                                         .enabled = it.enabled, .check = check,
                                         .submenu = it.kind == MI::Kind::submenu});
        }
        Menu menu{.id = kLispMenu, .entries = std::move(entries), .selected = m.menu_sel};
        if (m.lisp_menu_title && f.menu_bar)
            f.layers.push_back({std::move(menu), anchor::Below{target::MenuTitle{*m.lisp_menu_title}}});
        else
            f.layers.push_back({std::move(menu), anchor::AtCell{m.menu_at.value_or(Cell{2, 1})}});
    }
    return f;
}

bool frame_owns_keys(const Model& m) noexcept {
    return m.snapshot && (m.snapshot->lisp_menu ||
                          (m.tree_filter && m.tree_filter->typing && m.sidebar.value_or(false) && g_project && m.cols >= 100));
}

namespace {
/// Open menu I of the bar (wrapping), as a click on its title does.
void open_bar_menu(Model& m, int i) {
    const auto menus = menu_bar_menus(*m.snapshot);
    if (menus.empty() || !g_engine) return;
    const int n = static_cast<int>(menus.size());
    i = ((i % n) + n) % n;
    g_engine->post(eemacs::core::mouse::menu_bar_open(menus[static_cast<std::size_t>(i)].first));
    m.lisp_menu_title = MenuId{static_cast<std::uint8_t>(i)};
    m.menu_sel.reset();
}
} // namespace

bool menu_bar_key(Model& m, const maya::KeyEvent& k) {
    const auto* sk = std::get_if<maya::SpecialKey>(&k.key);
    if (!sk || *sk != maya::SpecialKey::F10 || k.mods.ctrl || k.mods.alt || k.mods.shift || !m.snapshot || !g_engine) return false;
    if (m.snapshot->debugging) return false;   // F10 steps
    bool terminal = false;                     // a program in a terminal has F10 for itself (htop, mc)
    for_each_window(m.tree, [&](const Window& w) { terminal |= w.selected && w.buffer.name.starts_with("*Terminal"); });
    if (terminal) return false;
    open_bar_menu(m, 0);
    return true;
}

void frame_key(Model& m, const maya::KeyEvent& k) {
    if (!m.snapshot) return;
    if (!m.snapshot->lisp_menu) {   // the project panel's filter has the keys
        if (m.tree_filter && m.tree_filter->typing && g_project) tree_filter_key(m, k);
        return;
    }
    using MK = eemacs::core::mouse::MenuKey;
    MK mk = MK::other;
    if (const auto* sk = std::get_if<maya::SpecialKey>(&k.key)) {
        using S = maya::SpecialKey;
        // along the bar: Left, and Right unless the row opens a menu of its own
        if (m.lisp_menu_title && (*sk == S::Left || *sk == S::Right)) {
            using MI = eemacs::core::Snapshot::MenuItemView;
            const auto& items = *m.snapshot->lisp_menu;
            const bool sub = m.menu_sel && *m.menu_sel >= 0 && static_cast<std::size_t>(*m.menu_sel) < items.size() &&
                             items[static_cast<std::size_t>(*m.menu_sel)].kind == MI::Kind::submenu;
            if (*sk == S::Left || !sub) {
                open_bar_menu(m, static_cast<int>(std::to_underlying(*m.lisp_menu_title)) + (*sk == S::Left ? -1 : 1));
                return;
            }
        }
        if (*sk == S::F10) { g_engine->post(eemacs::core::mouse::menu_close()); m.lisp_menu_title.reset(); m.menu_sel.reset(); return; }
        mk = *sk == S::Escape ? MK::close : *sk == S::Down ? MK::down : *sk == S::Up ? MK::up
           : *sk == S::Enter || *sk == S::Right ? MK::choose : MK::other;
    } else {
        const char32_t c = std::get<maya::CharKey>(k.key).codepoint;
        if (c == 0x07 || (k.mods.ctrl && c == U'g')) mk = MK::close;
        else if (c == 0x0e || (k.mods.ctrl && c == U'n')) mk = MK::down;
        else if (c == 0x10 || (k.mods.ctrl && c == U'p')) mk = MK::up;
        else if (c == U'\r' || c == U'\n') mk = MK::choose;
    }
    auto r = eemacs::core::mouse::lisp_menu_key(*m.snapshot->lisp_menu, m.menu_sel, mk);
    m.menu_sel = r.selected;
    if (!r.post.empty() && g_engine) {
        g_engine->post(r.post);
        m.lisp_menu_title.reset();
    }
}

void refresh_vc(Model& m, bool async) {
    if (!g_project || !m.vc) return;
    auto vc = m.vc;
    auto root = g_project->root();
    auto project = g_project;
    auto work = [vc, root, project] {
        auto status = std::make_shared<const eemacs::core::GitStatus>(eemacs::core::git_status(root));
        auto branch = project->branch();
        std::lock_guard lk(vc->mu);
        vc->bars.reset(root, std::move(status));
        vc->branch = std::move(branch);
    };
    if (!async) { work(); return; }
    std::thread([work, e = g_engine] {
        work();
        if (e) e->post("nil");   // a snapshot: the frame picks the marks up
    }).detach();
}

void rescan_project(Model& m) {
    if (!g_project) return;
    std::thread([root = g_project->root(), scan = m.scan, e = g_engine] {
        auto read = std::make_shared<const eemacs::core::Project>(eemacs::core::Project::scan(root));
        {
            std::lock_guard lk(scan->mu);
            scan->done = std::move(read);
        }
        if (e) e->post("nil");   // a snapshot: the panel shows it
    }).detach();
}

void send_key(const maya::KeyEvent& k) {
    if (!g_engine) return;
    eemacs::core::KeyMods mods{.ctrl = k.mods.ctrl, .meta = k.mods.alt, .shift = k.mods.shift, .super = k.mods.super_};
    if (const auto* sk = std::get_if<maya::SpecialKey>(&k.key)) {
        // Enter is a carriage return; a line feed is what Ctrl+J sends (the terminal panel's key)
        if (*sk == maya::SpecialKey::Enter && k.raw_sequence == "\n") {
            mods.ctrl = true;
            if (const auto key = eemacs::core::make_key(std::nullopt, U'j', mods)) g_engine->send(*key);
            return;
        }
        if (const auto key = eemacs::core::make_key(named_of(*sk), 0, mods)) g_engine->send(*key);
        return;
    }
    char32_t c = std::get<maya::CharKey>(k.key).codepoint;
    if (c >= 0x01 && c <= 0x1a && !mods.ctrl) {   // a control byte: C-letter
        mods.ctrl = true;
        c = U'a' + (c - 1);
    }
    // the kitty protocol sends the plain letter and says Shift apart; the engine reads it from the letter
    if (mods.shift && c >= U'a' && c <= U'z') c = c - U'a' + U'A';
    if (const auto key = eemacs::core::make_key(std::nullopt, c, mods)) g_engine->send(*key);
    else if (c >= 0x20) g_engine->type(utf8(c));   // plain text
}

namespace {

/// The byte of `text` under display column `x` (UTF-8, wide chars).
[[nodiscard]] std::uint32_t byte_at_display(std::string_view text, int x) {
    const int cp = col_at_display(text, 0, x);
    std::size_t b = 0;
    for (int i = 0; i < cp && b < text.size(); ++i) {
        ++b;
        while (b < text.size() && (static_cast<unsigned char>(text[b]) & 0xC0) == 0x80) ++b;
    }
    return static_cast<std::uint32_t>(b);
}

[[nodiscard]] eemacs::core::mouse::Button button_of(maya::MouseButton b) noexcept {
    using B = eemacs::core::mouse::Button;
    return b == maya::MouseButton::Right ? B::right : b == maya::MouseButton::Middle ? B::middle : B::left;
}

/// Scroll the view itself; Lisp's window-start follows, as in the GUI.
void scroll_view(Window& w, int top) {
    eemacs::core::LineScroll ls;
    ls.to(top, w.vp.text->line_count());
    w.vp.top = ls.top;
    g_engine->post(eemacs::core::mouse::scroll_to(std::to_underlying(w.id), ls.top));
}

/// What a click on a link, a task's box or a fold's line does, and Enter with Tab's mark on it.
void follow(Window& w, const document::Act act) {   // (a copy: a fold turned lays the document out again)
    const auto id = std::to_string(std::to_underlying(w.id));
    using eemacs::core::mouse::lisp_str;
    switch (act.kind) {
        case document::Act::Kind::fold: w.document->turn_fold(act.to); break;
        case document::Act::Kind::task:
            g_engine->post("(eemacs-preview-tick " + id + " " + std::to_string(act.line + 1) + ")");
            break;
        case document::Act::Kind::link:
            if (!act.to.starts_with('#')) g_engine->post("(eemacs-follow-link " + lisp_str(act.to) + " " + id + ")");
            else if (!w.document->go_to_anchor(std::string_view(act.to).substr(1)))
                g_engine->post("(message \"No heading here is called %s\" " + lisp_str(act.to.substr(1)) + ")");
            break;
    }
}

/// A left press on a document: what is under it, or (twice) to the text of the block there.
void document_press(Model& m, Window& w, int x, int y, Cell local) {
    const int id = std::to_underlying(w.id);
    const auto now = std::chrono::steady_clock::now();
    const bool again = m.press.window == id && m.press.x == x && m.press.y == y && now - m.press.at < std::chrono::milliseconds(400);
    m.press = Model::Press{.window = id, .x = x, .y = y, .count = again ? 2 : 1, .at = now};
    w.document->unfocus();
    if (const auto* a = w.document->act_under(local)) {
        g_engine->post("(eemacs-focus-pane " + std::to_string(id) + ")");
        follow(w, *a);
    } else if (again) {
        g_engine->post("(eemacs-preview-to-text " + std::to_string(id) + " " + std::to_string(w.document->line_under(local) + 1) + ")");
    } else g_engine->post("(eemacs-focus-pane " + std::to_string(id) + ")");
}

/// The scroll bar of `w` pressed or dragged at its row `y`, of `h`.
void scroll_bar_to(Window& w, int y, int h) {
    if (w.table && w.table->view.sheet()) w.table->scroll_to(ScrollBar::top_for(y, w.table->view.sheet()->rows(), h));
    else if (w.document) w.document->scroll_to(ScrollBar::top_for(y, static_cast<int>(w.document->layout().rows.size()), h));
    else scroll_view(w, ScrollBar::top_for(y, w.vp.text->line_count(), h));
}

[[nodiscard]] const char* segment_name(ModeSeg s) noexcept {
    switch (s) {
        case ModeSeg::badge:       return "badge";
        case ModeSeg::modified:    return "state";
        case ModeSeg::buffer:      return "buffer";
        case ModeSeg::position:    return "position";
        case ModeSeg::vc:          return "vc";
        case ModeSeg::major_mode:  return "major_mode";
        case ModeSeg::minor_modes: return "minor_modes";
        case ModeSeg::encoding:
        case ModeSeg::eol:         return "encoding";
        case ModeSeg::diagnostics: return "problems";
    }
    return "badge";
}

} // namespace

bool document_key(Model& m, const maya::KeyEvent& k) {
    // the key after one that begins a chord is Lisp's: C-x C-k, C-k v
    const auto* ch = std::get_if<maya::CharKey>(&k.key);
    const auto* sk = std::get_if<maya::SpecialKey>(&k.key);
    const char32_t letter = !ch ? 0 : k.mods.ctrl ? ch->codepoint : ch->codepoint >= 1 && ch->codepoint <= 26 ? U'a' + ch->codepoint - 1 : 0;
    const bool chord = std::exchange(m.chord, letter == U'x' || letter == U'c' || letter == U'k' || letter == U'h' ||
                                                  (sk && *sk == maya::SpecialKey::Escape));
    if (chord || !m.snapshot || !g_engine || m.snapshot->minibuffer || m.snapshot->find || m.snapshot->popup) return false;
    Window* w = find_window(m.tree, wid(m.snapshot->selected));
    if (w && w->table) return table_key(*w, k);
    if (w && w->media) return media_key(*w, k);
    if (w && w->picture && w->picture->player && w->picture->player->playing() && ch && ch->codepoint == U' ' && !k.mods.ctrl && !k.mods.alt && !k.mods.super_) {
        w->picture->player->toggle();
        return true;
    }
    if (!w || !w->document || k.mods.ctrl || k.mods.alt || k.mods.super_) return false;
    DocState& d = *w->document;
    const int page = std::max(1, d.height() - 2);
    if (ch) {
        if (ch->codepoint != U' ') return false;   // (q, g, ? are the buffer's own)
        d.scroll_by(k.mods.shift ? -page : page);
        return true;
    }
    using S = maya::SpecialKey;
    switch (*sk) {
        case S::Up:        d.scroll_by(-1); return true;
        case S::Down:      d.scroll_by(1); return true;
        case S::Backspace:
        case S::PageUp:    d.scroll_by(-page); return true;
        case S::PageDown:  d.scroll_by(page); return true;
        case S::Home:      d.scroll_to(0); return true;
        case S::End:       d.go_to_end(); return true;
        case S::Tab:       d.step(k.mods.shift ? -1 : 1); return true;
        case S::BackTab:   d.step(-1); return true;
        case S::Enter:
            if (const auto* a = d.focused()) follow(*w, *a);
            return true;
        default: return false;
    }
}

void send_mouse(Model& m, const maya::MouseEvent& e) {
    namespace mouse = eemacs::core::mouse;
    if (!g_engine || !m.snapshot) return;
    const int x = e.x.value - 1, y = e.y.value - 1;   // SGR is 1-based
    const bool press = e.kind == maya::MouseEventKind::Press;
    const bool wheel = e.button == maya::MouseButton::ScrollUp || e.button == maya::MouseButton::ScrollDown;
    // a drag / release belongs to the window the press was in, wherever the pointer went
    if (!press && m.press.down && !wheel) {
        if (m.press.bar) {
            Window* w = find_window(m.tree, wid(m.press.window));
            const auto bar = maya::hit_rect(encode(target::ScrollBar{wid(m.press.window)}));
            if (e.kind != maya::MouseEventKind::Move || !w || !bar) m.press.down = false;
            else scroll_bar_to(*w, y - bar->y, bar->h);
            return;
        }
        const Window* w = find_window(m.tree, wid(m.press.window));
        const auto rect = maya::hit_rect(encode(target::TextArea{wid(m.press.window)}));
        if (!w || !rect) { m.press.down = false; return; }
        const Cell c{std::clamp(x - rect->x, 0, std::max(0, rect->w - 1)), std::clamp(y - rect->y, 0, std::max(0, rect->h - 1))};
        const Pos p = TextArea::pos_at(w->vp, c);
        if (e.kind == maya::MouseEventKind::Move) {
            if (x != m.press.x || y != m.press.y) {
                m.press.dragged = true;
                g_engine->post(mouse::drag(m.press.window, p.line, p.col));
            }
            return;
        }
        m.press.down = false;   // release: a click (not a drag) follows a link, or selects
        if (!m.press.dragged) g_engine->post(mouse::click(m.press.window, p.line, p.col, m.press.count));
        return;
    }
    const auto hit = maya::hit_test(x, y);
    const auto t = hit ? decode(*hit) : std::nullopt;
    if (!t || !press) return;
    if (const auto* mi = std::get_if<target::MenuItem>(&*t); mi && mi->menu == kLispMenu) {
        g_engine->post(mouse::menu_choose(mi->item));
        m.menu_sel.reset();
        m.lisp_menu_title.reset();
        return;
    }
    if (const auto* mt = std::get_if<target::MenuTitle>(&*t)) {
        const auto i = static_cast<std::size_t>(std::to_underlying(mt->menu));
        if (m.snapshot->lisp_menu && m.lisp_menu_title == mt->menu) {
            g_engine->post(mouse::menu_close());
            m.lisp_menu_title.reset();
        } else if (const auto menus = menu_bar_menus(*m.snapshot); i < menus.size()) {
            g_engine->post(mouse::menu_bar_open(menus[i].first));
            m.lisp_menu_title = mt->menu;
            m.menu_sel.reset();
        }
        return;
    }
    if (m.snapshot->lisp_menu) {   // a press outside the open menu closes it
        g_engine->post(mouse::menu_close());
        m.lisp_menu_title.reset();
        m.menu_sel.reset();
        return;
    }
    // the project panel: the wheel scrolls it; a folder opens and closes, a file opens
    if (std::holds_alternative<target::SidebarRow>(*t) || std::holds_alternative<target::SidebarFilter>(*t)) {
        if (wheel) {
            const int last = std::max(0, static_cast<int>(panel_rows(m).size()) - 3);
            m.sidebar_top = std::clamp(m.sidebar_top + (e.button == maya::MouseButton::ScrollUp ? -3 : 3), 0, last);
            return;
        }
        const auto* row = std::get_if<target::SidebarRow>(&*t);
        if (e.button != maya::MouseButton::Left) return;
        if (!row) {   // its header: type to filter (again: back to the whole tree)
            if (m.tree_filter && m.tree_filter->typing) m.tree_filter.reset();
            else if (m.tree_filter) m.tree_filter->typing = true;
            else m.tree_filter = Model::TreeFilter{};
            m.sidebar_top = 0;
            return;
        }
        if (m.tree_filter) m.tree_filter->typing = false;   // (the keys go back to the file)
        activate_row(m, static_cast<std::size_t>(m.sidebar_top) + row->index);
        return;
    }
    // a press anywhere else hands the keys back to the file (the filter stays shown)
    if (m.tree_filter && !wheel) m.tree_filter->typing = false;
    // a pane's tabs (the middle button closes one), the workspaces over them, a completion
    if (const auto* bt = std::get_if<target::BufferTab>(&*t); bt && !wheel) {
        const Window* w = find_window(m.tree, bt->window);
        if (w && w->tabs && bt->index < w->tabs->size())
            g_engine->post(mouse::tab(std::to_underlying(bt->window), (*w->tabs)[bt->index].name, e.button == maya::MouseButton::Middle));
        return;
    }
    if (const auto* bc = std::get_if<target::BufferTabClose>(&*t); bc && !wheel) {
        const Window* w = find_window(m.tree, bc->window);
        if (w && w->tabs && bc->index < w->tabs->size())
            g_engine->post(mouse::tab(std::to_underlying(bc->window), (*w->tabs)[bc->index].name, true));
        return;
    }
    if (const auto* pb = std::get_if<target::PreviewButton>(&*t); pb && !wheel) {
        g_engine->post("(eemacs-preview-pane " + std::to_string(std::to_underlying(pb->window)) + ")");
        return;
    }
    if (const auto* tb = std::get_if<target::Tab>(&*t); tb && !wheel) {
        g_engine->post(mouse::workspace(tb->index, e.button == maya::MouseButton::Middle));
        return;
    }
    if (const auto* tc = std::get_if<target::TabClose>(&*t); tc && !wheel) { g_engine->post(mouse::workspace(tc->index, true)); return; }
    if (std::holds_alternative<target::TabNew>(*t) && !wheel) { g_engine->post(mouse::workspace_new()); return; }
    if (const auto* pi = std::get_if<target::PopupItem>(&*t); pi && m.snapshot->popup) {
        if (!wheel) g_engine->post(mouse::popup_insert(m.snapshot->popup->offset + pi->index));
        return;
    }
    if (const auto* pa = std::get_if<target::PageAction>(&*t); pa && !wheel) {
        const auto wc = eemacs::core::welcome(naming_of(*m.snapshot), true);
        const auto c = pa->index < wc.rows.size() ? wc.rows[pa->index].command : wc.footer_command;
        g_engine->post("(progn (select-window (or (eemacs--window-by-id " + std::to_string(std::to_underlying(pa->window)) +
                       ") (selected-window))) " + eemacs::core::command_lisp(c) + ")");
        return;
    }
    if (const auto* pr = std::get_if<target::PageRecent>(&*t); pr && !wheel) {
        if (pr->index < m.snapshot->recent.size())
            g_engine->post("(find-file " + mouse::lisp_str(m.snapshot->recent[pr->index]) + ")");
        return;
    }
    if (const auto* fp = std::get_if<target::FormatLinePart>(&*t)) {
        const Window* w = find_window(m.tree, fp->window);
        const auto rect = maya::hit_rect(*hit);
        if (!w || !rect || wheel) return;
        const auto& line = fp->line == 2 ? w->lisp_tab_line : fp->line == 1 ? w->lisp_header_line : w->lisp_mode_line;
        if (!line) return;
        const auto* c = mouse::click_at(*line, byte_at_display(line->text, x - rect->x));
        if (!c) return;
        using L = mouse::Line;
        g_engine->post(mouse::format_line(std::to_underlying(fp->window),
                                          fp->line == 2 ? L::tab : fp->line == 1 ? L::header : L::mode, c->charpos,
                                          button_of(e.button)));
        return;
    }
    if (const auto* cd = std::get_if<target::Candidate>(&*t)) {
        if (wheel) { g_engine->post(mouse::completion_wheel(e.button == maya::MouseButton::ScrollDown)); return; }
        // the list drawn is the slice from `offset`
        const int offset = m.snapshot->minibuffer ? m.snapshot->minibuffer->offset : 0;
        g_engine->post(mouse::candidate(offset + cd->index));
        return;
    }
    if (const auto* cr = std::get_if<target::HeaderCrumb>(&*t); cr && !wheel) {
        const Window* w = find_window(m.tree, cr->window);
        const auto* v = m.snapshot->window(std::to_underlying(cr->window));
        const auto* b = v ? m.snapshot->buffer(v->buffer) : nullptr;
        if (w && b)
            g_engine->post(mouse::crumb(v->id, mouse::crumb_dir(b->file, w->buffer.dirs.size(), cr->index)));
        return;
    }
    if (std::holds_alternative<target::HostChip>(*t) && !wheel) {
        if (g_engine) g_engine->post("(call-interactively #'eemacs-remote-menu)");
        return;
    }
    if (const auto* seg = std::get_if<target::ModeLineSeg>(&*t); seg && !wheel) {
        g_engine->post(mouse::mode_line_segment(std::to_underlying(seg->window), segment_name(seg->seg)));
        return;
    }
    if (const auto* sb = std::get_if<target::ScrollBar>(&*t); sb && !wheel) {
        const auto rect = maya::hit_rect(*hit);
        if (Window* w = find_window(m.tree, sb->window); w && rect) {
            m.press = Model::Press{.window = std::to_underlying(sb->window), .down = true, .bar = true};
            scroll_bar_to(*w, y - rect->y, rect->h);
        }
        return;
    }
    if (const auto* gu = std::get_if<target::Gutter>(&*t); gu && !wheel) {   // a line number: select the line
        const Window* w = find_window(m.tree, gu->window);
        const auto rect = maya::hit_rect(*hit);
        if (w && rect && e.button == maya::MouseButton::Left)
            g_engine->post(mouse::select_line(std::to_underlying(gu->window),
                                              TextArea::pos_at(*w->vp.text, w->vp.top, 0, Cell{0, y - rect->y}).line));
        return;
    }
    // the wheel over a window's edges scrolls its text
    const auto over = [&]() -> std::optional<WindowId> {
        if (const auto* a = std::get_if<target::TextArea>(&*t)) return a->window;
        if (const auto* a = std::get_if<target::Gutter>(&*t)) return a->window;
        if (const auto* a = std::get_if<target::ScrollBar>(&*t)) return a->window;
        return std::nullopt;
    }();
    if (wheel) {
        const int by = e.button == maya::MouseButton::ScrollUp ? -mouse::kWheelLines : mouse::kWheelLines;
        if (Window* w = over ? find_window(m.tree, *over) : nullptr; w && w->document) w->document->scroll_by(by);
        else if (w && w->table) e.mods.shift ? w->table->across(by > 0 ? 1 : -1) : w->table->scroll_by(by);
        else if (w && w->media) w->media->player->volume(w->media->player->now()->volume + (by > 0 ? -5 : 5));
        else if (w && !w->picture) scroll_view(*w, w->vp.top + by);
        return;
    }
    const auto* ta = std::get_if<target::TextArea>(&*t);
    if (!ta) return;
    Window* w = find_window(m.tree, ta->window);
    const auto rect = maya::hit_rect(*hit);
    if (!w || !rect) return;
    if (w->media) {
        if (e.button == maya::MouseButton::Left || e.button == maya::MouseButton::Right) media_press(*w, Cell{x - rect->x, y - rect->y}, e.button == maya::MouseButton::Right);
        return;
    }
    if (w->picture) {   // no text to point at
        g_engine->post("(eemacs-focus-pane " + std::to_string(std::to_underlying(w->id)) + ")");
        return;
    }
    if (w->table) {
        if (e.button == maya::MouseButton::Left || e.button == maya::MouseButton::Right)
            table_press(m, *w, x, y, Cell{x - rect->x, y - rect->y}, e.button == maya::MouseButton::Right, e.mods.shift);
        return;
    }
    if (w->document) {
        const Cell local{x - rect->x, y - rect->y};
        if (e.button == maya::MouseButton::Left) document_press(m, *w, x, y, local);
        else if (e.button == maya::MouseButton::Right) {
            const std::string on = std::to_string(std::to_underlying(w->id));
            m.menu_at = Cell{x, y};
            m.lisp_menu_title.reset();   // at the pointer
            g_engine->post("(eemacs-focus-pane " + on + ")");
            g_engine->post("(eemacs-preview-menu " + on + " " + std::to_string(w->document->line_under(local) + 1) + " \"\")");
        }
        return;
    }
    const int id = std::to_underlying(ta->window);
    const Pos p = TextArea::pos_at(w->vp, Cell{x - rect->x, y - rect->y});
    if (e.button == maya::MouseButton::Left) {
        // Ctrl+click goes to the definition, Alt+click puts another cursor there (as the window does)
        if (e.mods.ctrl) { g_engine->post(mouse::definition_at(id, p.line, p.col)); return; }
        if (e.mods.alt) { g_engine->post(mouse::cursor_add_at(id, p.line, p.col)); return; }
        // double / triple click: the same cell within the double-click time
        const auto now = std::chrono::steady_clock::now();
        const bool again = m.press.window == id && m.press.x == x && m.press.y == y &&
                           now - m.press.at < std::chrono::milliseconds(400);
        m.press = Model::Press{.window = id, .x = x, .y = y, .count = again ? std::min(3, m.press.count + 1) : 1,
                               .at = now, .dragged = false, .down = true};
        if (m.press.count == 1) g_engine->post(mouse::press(id, p.line, p.col, mouse::Button::left, false));
        return;
    }
    if (e.button == maya::MouseButton::Right) m.menu_at = Cell{x, y};
    g_engine->post(mouse::press(id, p.line, p.col, button_of(e.button), m.snapshot->context_menu_mode));
}

void sync_frame_size(const Model& m, int cols, int lines) {
    static int sent_cols = -1, sent_lines = -1, sent_text = -1, sent_left = -1;
    if (!g_engine || cols <= 0 || lines <= 0) return;
    int lo = cols, hi = 0;
    for_each_window(m.tree, [&](const Window& w) {
        if (const auto r = maya::hit_rect(encode(target::TextArea{w.id}))) {
            lo = std::min(lo, r->x);
            hi = std::max(hi, r->x + r->w);
        }
    });
    const int text = hi > lo ? std::clamp(hi - lo, 10, cols) : cols;
    const int left = hi > lo ? std::clamp(lo, 0, cols - text) : 0;
    if (cols == sent_cols && lines == sent_lines && text == sent_text && left == sent_left) return;
    sent_cols = cols, sent_lines = lines, sent_text = text, sent_left = left;
    g_engine->resize(std::max(10, cols), std::max(4, lines), text, left);
}

std::optional<std::uint32_t> hover_moved(Model& m, const maya::MouseEvent& e) {
    const bool wheel = e.button == maya::MouseButton::ScrollUp || e.button == maya::MouseButton::ScrollDown;
    if (e.kind != maya::MouseEventKind::Move || wheel || m.press.down) {   // a press, the wheel, a drag: no card
        m.hover.reset();
        m.hover_pending.reset();
        return std::nullopt;
    }
    std::optional<Model::Hover> under;
    if (m.snapshot && !m.snapshot->minibuffer && !m.snapshot->lisp_menu)
        if (const auto hit = maya::hit_test(e.x.value - 1, e.y.value - 1))
            if (const auto t = decode(*hit))
                if (const auto* ta = std::get_if<target::TextArea>(&*t))
                    if (const Window* w = find_window(m.tree, ta->window); w && !w->page && !w->utility && !w->document && !w->table && !w->picture && !w->media)
                        if (const auto rect = maya::hit_rect(*hit)) {
                            const Pos p = TextArea::pos_at(w->vp, Cell{e.x.value - 1 - rect->x, e.y.value - 1 - rect->y});
                            // the word there: letters, digits, _ and whatever is not ASCII
                            if (p.line >= 0 && p.line < w->vp.text->line_count()) {
                                const std::string_view s = w->vp.text->line(p.line);
                                const auto wordy = [&](std::size_t b) {
                                    const auto c = static_cast<unsigned char>(s[b]);
                                    return c >= 0x80 || c == '_' || (c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'z');
                                };
                                std::size_t b = byte_of_col(s, p.col);
                                if (b < s.size() && wordy(b)) {
                                    int col = p.col;
                                    while (b > 0 && wordy(b - 1)) {
                                        --b;
                                        if ((static_cast<unsigned char>(s[b]) & 0xC0) != 0x80) --col;
                                    }
                                    under = Model::Hover{std::to_underlying(ta->window), p.line, col};
                                }
                            }
                        }
    if (under == m.hover || (under && under == m.hover_pending)) return std::nullopt;   // still on the same word
    m.hover.reset();
    m.hover_pending = under;
    if (!under) return std::nullopt;
    return ++m.hover_seq;
}

void hover_fire(Model& m, std::uint32_t seq) {
    if (seq != m.hover_seq || !m.hover_pending || !g_engine) return;   // the pointer moved on
    m.hover = std::exchange(m.hover_pending, std::nullopt);
    g_engine->post("(eemacs-hover " + std::to_string(m.hover->window) + " " + std::to_string(m.hover->line + 1) + " " +
                   std::to_string(m.hover->col) + ")");
}

} // namespace live
