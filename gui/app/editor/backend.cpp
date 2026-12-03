// eemacs::app — the backend link: snapshots in, keys and clicks out (backend.hpp).

#include "editor/backend.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>

#include <eemacs/core/palette.hpp>

#include "editor/commands.hpp"
#include "editor/images.hpp"
#include "editor/vcs.hpp"

namespace eemacs::app {

namespace {

using mayag::Key;

/// The character a printable key types, US layout.
[[nodiscard]] char32_t key_char(Key k, bool shift) {
    const auto u = std::to_underlying(k);
    if (k >= Key::a && k <= Key::z) {
        const char32_t c = U'a' + static_cast<char32_t>(u - std::to_underlying(Key::a));
        return shift ? c - 32 : c;
    }
    if (k >= Key::n0 && k <= Key::n9) {
        static constexpr char32_t plain[] = U"0123456789", shifted[] = U")!@#$%^&*(";
        const auto i = static_cast<std::size_t>(u - std::to_underlying(Key::n0));
        return shift ? shifted[i] : plain[i];
    }
    switch (k) {
        case Key::space:         return U' ';
        case Key::minus:         return shift ? U'_' : U'-';
        case Key::equal:         return shift ? U'+' : U'=';
        case Key::bracket_left:  return shift ? U'{' : U'[';
        case Key::bracket_right: return shift ? U'}' : U']';
        case Key::backslash:     return shift ? U'|' : U'\\';
        case Key::semicolon:     return shift ? U':' : U';';
        case Key::quote:         return shift ? U'"' : U'\'';
        case Key::comma:         return shift ? U'<' : U',';
        case Key::period:        return shift ? U'>' : U'.';
        case Key::slash:         return shift ? U'?' : U'/';
        case Key::grave:         return shift ? U'~' : U'`';
        default:                 return 0;
    }
}

/// A function key's Emacs name ("return", "prior"); empty if it isn't one.
[[nodiscard]] std::string_view key_symbol(Key k) {
    switch (k) {
        case Key::enter:     return "return";
        case Key::tab:       return "tab";
        case Key::backspace: return "backspace";
        case Key::del:       return "delete";
        case Key::insert:    return "insert";
        case Key::escape:    return "escape";
        case Key::left:      return "left";
        case Key::right:     return "right";
        case Key::up:        return "up";
        case Key::down:      return "down";
        case Key::home:      return "home";
        case Key::end:       return "end";
        case Key::page_up:   return "prior";
        case Key::page_down: return "next";
        default: break;
    }
    if (k >= Key::f1 && k <= Key::f12) {
        static constexpr std::string_view f[] = {"f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12"};
        return f[std::to_underlying(k) - std::to_underlying(Key::f1)];
    }
    return {};
}

[[nodiscard]] Pos pos_of(eemacs::core::TextPos p) { return Pos{p.line, p.col}; }

/// A window's display map with its images sized (measured from their
/// headers) and their textures found; pictures not decoded yet are queued
/// for update() to decode on a worker (drawn as an empty frame meanwhile).
[[nodiscard]] std::shared_ptr<const eemacs::core::DisplayMap> with_pictures(Model& m, const eemacs::core::DisplayMap& dm,
                                                                           const std::vector<eemacs::core::ImageSpec>& images) {
    return dm.with_images(
        [&](int i) -> eemacs::core::DisplayMap::ImageFit {
            if (i < 1 || i > static_cast<int>(images.size())) return {};
            const auto& spec = images[static_cast<std::size_t>(i - 1)];
            const auto nat = measure_image(spec);
            if (!nat) return {};
            const auto [w, h] = eemacs::core::image_display_size(spec, nat->first, nat->second);
            const auto key = std::tuple{spec.key, static_cast<int>(w), static_cast<int>(h)};
            auto [it, fresh] = m.pictures.try_emplace(key);
            if (fresh) m.pictures_wanted.emplace_back(spec, static_cast<int>(w), static_cast<int>(h));
            return {.handle = it->second.handle, .w = w, .h = h};
        },
        m.look.cell_w, m.look.line_h);
}

[[nodiscard]] int modified_count(const eemacs::core::Snapshot& s) {
    int n = 0;
    for (const auto& t : s.tabs) n += t.modified;
    return n;
}

/// The window a new Lisp window copies its look from: a code window on
/// screen (line numbers, guides as the settings left them), never a page.
[[nodiscard]] Window like_any(const WindowNode& tree) {
    std::optional<Window> w;
    for_each_window(tree, [&](const Window& x) {
        if (!w && !is_page(x.buffer.name) && !x.page && !x.buffer.name.starts_with(' ')) w = x;
    });
    Window t = w ? *w : Window{};
    t.page.reset();
    t.tabs.reset();
    t.vp = Viewport{};
    t.header_line = true;
    return t;
}

struct Build {
    Model&                         m;
    const eemacs::core::Snapshot&  s;
    const WindowNode&              old;
    const Window                   like;
    std::uint16_t                  next_split = 1;

    [[nodiscard]] WindowNode node(const eemacs::core::Layout& l) {
        if (l.kind == eemacs::core::Layout::Kind::window) return WindowNode{window(l.window)};
        Split sp;
        sp.id = SplitId{next_split++};
        sp.axis = l.kind == eemacs::core::Layout::Kind::side_by_side ? Axis::row : Axis::column;
        for (const auto& k : l.kids) sp.children.push_back(node(k));
        // Lisp's sizes (a which-key side window, shrink-window, balance-windows):
        // its proportions, whenever they changed since Lisp last sent them; else
        // keep the split's own (a divider dragged here)
        std::vector<float> lisp;
        for (const auto& k : l.kids) {
            const int n = sp.axis == Axis::row ? k.cols : k.lines;
            // stacked: Lisp's lines count its mode line, not the frontend's own
            // tab line and breadcrumbs (about two rows more per window), so a
            // 4-line *Warnings* keeps a text area
            if (n > 0) lisp.push_back(static_cast<float>(n) + (sp.axis == Axis::row ? 0.0f : 2.0f));
        }
        if (lisp.size() != l.kids.size()) lisp.clear();
        const auto* prev = split_in(old, sp.id);
        const bool same_shape = prev && prev->children.size() == sp.children.size();
        if (!lisp.empty() && (!same_shape || prev->lisp_weights != lisp)) sp.weights = lisp;
        else if (same_shape) sp.weights = prev->weights;
        sp.lisp_weights = std::move(lisp);
        return WindowNode{std::move(sp)};
    }

    [[nodiscard]] static const Split* split_in(const WindowNode& n, SplitId id) noexcept {
        const auto* sp = std::get_if<Split>(&n.node);
        if (!sp) return nullptr;
        if (sp->id == id) return sp;
        for (const auto& k : sp->children)
            if (const auto* f = split_in(k, id)) return f;
        return nullptr;
    }

    [[nodiscard]] Window window(int id) {
        const auto wid = WindowId{static_cast<std::uint16_t>(id)};
        const Window* prev = find_window(old, wid);
        Window w = prev ? *prev : like;
        w.id = wid;
        w.number = id;
        w.selected = id == s.selected;
        const auto* v = s.window(id);
        const auto* b = v ? s.buffer(v->buffer) : nullptr;
        if (!v || !b) return w;
        const bool same_buffer = prev && prev->buffer.name == b->name;
        w.buffer = BufferInfo{};   // only what Lisp and the disk say (problems and symbols: M4)
        w.buffer.name = b->name;
        w.buffer.modified = b->modified;
        w.buffer.readonly = b->read_only;
        w.buffer.major_mode = b->mode;
        if (!b->file.empty()) {
            // the breadcrumb: folders from the project root down (outside it: the parent folder)
            const std::filesystem::path p(b->file);
            std::error_code ec;
            const auto rel = g_project ? std::filesystem::relative(p.parent_path(), g_project->root(), ec)
                                       : std::filesystem::path();
            if (g_project && !ec && !rel.empty() && !rel.native().starts_with("..")) {
                if (rel != ".")
                    for (const auto& part : rel) w.buffer.dirs.push_back(part.string());
                w.buffer.vc_branch = m.branch;
            } else if (p.has_parent_path() && p.parent_path().has_filename()) {
                w.buffer.dirs.push_back(p.parent_path().filename().string());
            }
        }
        {
            auto txt = std::make_shared<Text>(*Text::of(b->doc));
            txt->faces = s.faces;   // faces Lisp named in the runs
            w.vp.text = std::move(txt);
        }
        if (is_page(b->name)) {   // the start page / Settings: drawn as a page (view() fills w.page)
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
        } else if (prev && (is_page(prev->buffer.name) || prev->buffer.name.starts_with(' '))) {
            w.display = like.display;   // back to code: the code look
        }
        {
            // the buffer's Lisp chose (dashboard off, a mode hook on): it wins when
            // drawn, as in GNU; display.numbers stays the frontend's own setting
            using N = eemacs::core::BufferView::Numbers;
            w.lisp_numbers.reset();
            w.app_buffer = b->special;
            w.no_trailing = b->no_trailing;
            {
                using C = eemacs::core::BufferView::Cursor;
                w.caret.reset();
                if (b->cursor != C::frontend)
                    w.caret = b->cursor == C::none ? Look::Caret::none : b->cursor == C::bar ? Look::Caret::bar
                            : b->cursor == C::underline ? Look::Caret::underline : Look::Caret::block;
            }
            if (b->numbers != N::frontend)
                w.lisp_numbers = b->numbers == N::off ? LineNumbers::off
                               : b->numbers == N::relative ? LineNumbers::relative : LineNumbers::absolute;
        }
        w.page.reset();
        const Pos point = pos_of(v->point);
        const bool moved = !same_buffer || prev->vp.point != point;
        w.vp.point = point;
        if (v->mark) w.vp.mark = pos_of(*v->mark);
        else w.vp.mark.reset();
        // isearch matches, the paren, problems: Lisp's overlays, drawn by core's index
        if (!prev || prev->vp.decorations.size() != v->overlays.size() || !v->overlays.empty())
            w.vp.decorations = Overlays(v->overlays);
        w.vp.display = v->display;   // folds, display strings, overlay strings
        if (v->display && !v->images.empty()) w.vp.display = with_pictures(m, *v->display, v->images);
        if (w.vp.hover != v->hover) { w.vp.hover = v->hover; w.vp.hovered = -1; }
        w.vp.marks = v->marks;
        w.vp.left_margin = v->left_margin;
        w.vp.right_margin = v->right_margin;
        w.lisp_mode_line = v->mode_line;       // customized formats: Lisp's own lines
        w.lisp_header_line = v->header_line;
        w.lisp_tab_line = v->tab_line;
        w.faces = s.faces;
        // flymake's problems (eglot's when a server runs): underlines, gutter dots,
        // the message at the line's end, ticks on the scroll bar, mode-line counts
        w.vp.diagnostics.clear();
        for (const auto& d : b->diagnostics) {
            using S = eemacs::core::DiagnosticView::Severity;
            const Severity sev = d.severity == S::error ? Severity::error : d.severity == S::warning ? Severity::warning
                                                                                                  : Severity::note;
            Range r{pos_of(d.beg), pos_of(d.end)};
            if (r.end == r.beg) r.end.col = r.beg.col + 1;   // a point diagnostic: underline one character
            w.vp.diagnostics.push_back({r, sev, d.message});
            auto& n = w.buffer.diagnostics;
            (sev == Severity::error ? n.errors : sev == Severity::warning ? n.warnings : n.notes)++;
        }
        if (b->lsp) w.buffer.minor_modes = {"Eglot"};
        if (!same_buffer) {   // a new buffer here: start at Lisp's window-start
            w.vp.scroll = std::make_shared<mayag::ScrollState>();
            w.vp.pos = {};
            w.vp.pos.to(v->start_line, w.vp.text->line_count());
            w.vp.fringe.clear();
        }
        if (moved) TextArea::reveal(w.vp, m.look);   // follow point, not the wheel
        return w;
    }
};

} // namespace

std::string profile_form(const Model& m) {
    return std::string("(eemacs-set-profile '") + (beginner(m) ? "beginner" : "emacs") + " '" +
           (m.keymap == mayag::Keymap::mac ? "mac" : "pc") + ")";
}

std::string faces_setup_lisp() {
    std::filesystem::path dir;
    if (const char* x = std::getenv("XDG_CACHE_HOME"); x && *x) dir = std::filesystem::path(x) / "eemacs" / "themes";
    else if (const char* h = std::getenv("HOME"); h && *h) dir = std::filesystem::path(h) / ".cache" / "eemacs" / "themes";
    else dir = std::filesystem::temp_directory_path() / "eemacs-themes";
    std::string lisp = "(progn (eemacs--colour-display)";
    if (themes::write_theme_files(dir.string())) {
        std::string d = "\"";
        for (const char c : dir.string()) {
            if (c == '"' || c == '\\') d += '\\';
            d += c;
        }
        d += "\"";
        // appended: a theme Emacs ships (modus-vivendi ...) loads Emacs's file
        lisp += " (add-to-list 'custom-theme-load-path " + d + " t)";
    }
    return lisp + ")";
}

bool frame_owns_keys(const Model& m, const mayag::KeyEvent* k) noexcept {
    if (k && k->key == mayag::Key::f10 && !k->mods.ctrl && !k->mods.alt) return true;   // the menu bar
    if (m.open_menu) return true;
    if (m.snapshot && m.snapshot->lisp_menu) return true;   // Lisp's menu takes the keys while open
    if (m.tree_filter && m.tree_filter->typing) return true;
    return std::holds_alternative<overlay::Onboarding>(m.overlay) || std::holds_alternative<overlay::QuitPrompt>(m.overlay) ||
           std::holds_alternative<overlay::Context>(m.overlay) || std::holds_alternative<overlay::TreeMenu>(m.overlay) ||
           std::holds_alternative<overlay::ChangeMenu>(m.overlay);
}

std::optional<eemacs::core::Key> emacs_key(const mayag::KeyEvent& k) {
    eemacs::core::Key out;
    out.ctrl = k.mods.ctrl;
    out.meta = k.mods.alt;
    out.super = k.mods.super;
    if (const auto sym = key_symbol(k.key); !sym.empty()) {
        out.name = std::string(sym);
        out.shift = k.mods.shift;
        return out;
    }
    const char32_t c = key_char(k.key, k.mods.shift);
    if (c == 0) return std::nullopt;                                          // a bare modifier
    if (!k.mods.ctrl && !k.mods.alt && !k.mods.super) return std::nullopt;   // its text comes as text
    out.ch = c;
    return out;
}

void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> snap) {
    if (!snap) return;
    m.snapshot = snap;
    const auto& s = *snap;
    apply_faces(m, s.faces);   // Lisp's faces are the frame's colours
    // Settings changed a Customize option: Lisp has its new value now, save it
    if (!m.custom_pending.empty() && s.custom)
        for (const auto& it : s.custom->items)
            if (m.custom_pending.erase(it.symbol)) save_custom_option(m, it.symbol, it.lisp);
    // Lisp knows the profile (Escape in the minibuffer depends on it)
    if (g_engine && m.engine_profile != static_cast<int>(m.profile)) {
        m.engine_profile = static_cast<int>(m.profile);
        g_engine->post(profile_form(m));
    }
    Build b{m, s, m.tree, like_any(m.tree)};
    m.tree = b.node(s.layout);
    // child frames: their windows are built like any window, but bare (no
    // tab line, header, mode line, gutter, scroll bar), and float over the frame
    m.child_frames.clear();
    for (const auto& cf : s.child_frames) {
        Window w = b.window(cf.window);
        // the minibuffer shown in a child frame (vertico-posframe): its lines
        // as Lisp composed them, overlay candidates included
        if (s.minibuffer && s.minibuffer->shown_in == cf.window && !s.minibuffer->lines.empty())
            w.lisp_lines = LispLines{s.minibuffer->lines, s.minibuffer->cursor_line, s.minibuffer->cursor_col};
        else w.lisp_lines.reset();
        w.tabs.reset();
        w.header_line = false;
        w.mode_line = false;
        w.lisp_mode_line.reset();
        w.lisp_header_line.reset();
        w.lisp_tab_line.reset();
        w.display.numbers = LineNumbers::off;
        w.display.scroll_bar = false;
        w.display.hl_line = false;
        w.display.fill_column.reset();
        w.display.indent_guides = false;
        w.display.sideline = false;
        w.display.trailing_whitespace = false;
        w.display.cursor = false;   // a child frame's cursor is hidden, as Emacs's tty child frames
        w.selected = false;
        m.child_frames.push_back({std::move(w), cf.left, cf.top, cf.width, cf.height, cf.border, cf.anchor, cf.dx, cf.dy});
    }
    m.selected = WindowId{static_cast<std::uint16_t>(s.selected)};
    m.minibuffer.reset();   // the engine's minibuffer is drawn from the snapshot
    // workspace tabs are Lisp's tab-bar; the frame's tab bar draws them
    if (!s.workspaces.empty()) {
        m.tabs = eemacs::core::Tabs::named(s.workspaces);
        m.tabs.select(s.workspace);
        m.shown_tab = m.tabs.current_id();
        m.tab_layouts.clear();
    }
    // the file tabs (tab-line-mode): every file buffer, the shown one current
    std::vector<TabLine::Tab> tabs;
    for (const auto& t : s.tabs) tabs.push_back({t.name, t.modified});
    // a save (a buffer stopped being modified) can change git's view of it
    if (m.snapshot_prev_modified != modified_count(s)) {
        if (modified_count(s) < m.snapshot_prev_modified) refresh_git(m);
        m.snapshot_prev_modified = modified_count(s);
    }
    for_each_window(m.tree, [&](Window& w) {
        // change bars against HEAD (diff-hl), unsaved edits included
        const auto* v = s.window(static_cast<int>(std::to_underlying(w.id)));
        const auto* b = v ? s.buffer(v->buffer) : nullptr;
        if (b && !is_page(b->name)) apply_change_bars(m, w, b->file);
        w.header_line = m.breadcrumbs && !is_page(w.buffer.name);   // a setting, not window state
        // a utility window (which-key, transient, a package's " *popup*"): an
        // internal buffer with no mode line. GNU gives it no tab line; here it
        // gets no file tabs, crumbs, numbers or cursor either
        const bool utility = b && b->name.starts_with(' ') && w.lisp_mode_line && w.lisp_mode_line->none;
        if (utility) {
            w.header_line = false;
            w.tabs.reset();
            w.lisp_numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
            w.display.hl_line = false;
            w.display.scroll_bar = false;
            w.display.cursor = false;
            return;
        }
        if (tabs.empty() || !m.file_tabs) {
            w.tabs.reset();
            return;
        }
        w.tabs = tabs;
        w.current_tab = -1;
        for (std::size_t i = 0; i < tabs.size(); ++i)
            if (tabs[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
    });
}

namespace {
/// "buffer-menu-open" → "Buffer menu open": a symbol, readable.
[[nodiscard]] std::string readable(std::string_view sym) {
    std::string s(sym);
    for (char& c : s)
        if (c == '-') c = ' ';
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 32);
    return s;
}

[[nodiscard]] Completions completions_of(const Model& m, const eemacs::core::MinibufferView& mb) {
    Completions c;
    c.total = std::max(mb.total, 1);   // windowed: rows are the visible slice
    c.offset = mb.offset;
    c.selected = mb.selected;
    c.rows = 10;
    // beginners never see Lisp: commands by their title, keys in the
    // keyboard's notation (accepting still goes by the symbol, in Lisp)
    const bool plain = beginner(m) && mb.category == "command";
    for (const auto& r : mb.rows) {
        Candidate cand{.text = r.text, .annotation = r.annotation, .matches = r.matches};
        if (mb.category == "search") {
            // "file:line:col:text" -> under a FILE heading: the line's text, "line N" beside it
            const auto c1 = r.text.find(':'), c2 = c1 == std::string::npos ? c1 : r.text.find(':', c1 + 1);
            if (c2 != std::string::npos) {
                std::size_t body = c2 + 1;
                if (const auto c3 = r.text.find(':', body);
                    c3 != std::string::npos && c3 > body &&
                    std::all_of(r.text.begin() + static_cast<std::ptrdiff_t>(body), r.text.begin() + static_cast<std::ptrdiff_t>(c3),
                                [](char ch) { return ch >= '0' && ch <= '9'; }))
                    body = c3 + 1;
                while (body < r.text.size() && (r.text[body] == ' ' || r.text[body] == '\t')) ++body;
                cand.group = r.text.substr(0, c1);
                cand.annotation = (beginner(m) ? "line " : "") + r.text.substr(c1 + 1, c2 - c1 - 1);
                cand.text = r.text.substr(body);
                const int skip = col_count(std::string_view(r.text).substr(0, body));
                cand.matches.clear();
                for (const int i : r.matches)
                    if (i >= skip) cand.matches.push_back(i - skip);
            }
        }
        if (plain) {
            const auto known = eemacs::core::command_named(r.text);
            cand.text = known ? std::string(label_for(m, *known)) : readable(r.text);
            if (known) cand.annotation = std::string(eemacs::core::info(*known).summary);
            cand.matches = eemacs::core::orderless(cand.text, mb.input).value_or(std::vector<int>{});
        }
        if (!r.keys.empty()) cand.keys = beginner(m) ? pretty_keys(r.keys, key_style(m)) : r.keys;
        c.candidates.push_back(std::move(cand));
    }
    if (mb.total == 0) c.candidates.clear();
    return c;
}
} // namespace

EchoState engine_echo(const Model& m) {
    const auto& s = *m.snapshot;
    // the find bar says it all for a beginner (no "I-search:" in the echo area)
    if (s.find && beginner(m) && !s.minibuffer) return echo::Idle{};
    if (s.minibuffer) {
        const auto& mb = *s.minibuffer;
        // vertico-posframe & co. show it in a child frame and scroll it away here
        if (mb.shown_in != 0) return echo::Idle{};
        echo::Prompt p{.minibuffer = Minibuffer{.prompt = mb.prompt, .input = mb.input, .cursor = mb.cursor}};
        if (!mb.lines.empty()) {   // vertico / icomplete / fido draw the minibuffer: theirs, as composed
            p.lisp_lines = mb.lines;
            p.faces = s.faces;
            p.cursor_line = mb.cursor_line;
            p.cursor_col = mb.cursor_col;
            return p;
        }
        if (mb.completing) {
            p.minibuffer.count = std::to_string(mb.total ? mb.selected + 1 : 0) + "/" + std::to_string(mb.total);
            if (beginner(m)) return echo::Idle{};   // beginners get the palette instead
            p.completions = completions_of(m, mb);
        }
        return p;
    }
    if (s.echo.empty()) return echo::Idle{};
    return echo::Message{echo::Severity::info, s.echo};
}

std::optional<Palette> engine_palette(const Model& m) {
    if (!m.snapshot || !m.snapshot->minibuffer || !m.snapshot->minibuffer->completing || !beginner(m)) return std::nullopt;
    const auto& mb = *m.snapshot->minibuffer;
    // the prompt says what's being chosen, in a beginner's words
    std::string placeholder = mb.category == "command" ? "Type a command"
                            : mb.category == "file"    ? "Open a file"
                            : mb.category == "buffer"  ? "Go to an open file"
                            : mb.category == "search"  ? "Search every file in the project"
                                                       : mb.prompt;
    return Palette{.input = mb.input,
                   .cursor = mb.cursor,
                   .placeholder = std::move(placeholder),
                   .count = eemacs::core::result_count(mb.total),
                   .hint = "\u2191\u2193 to choose \u00B7 Enter to open \u00B7 Esc to close",
                   .list = completions_of(m, mb)};
}

std::optional<CompletionPopup> engine_popup(const Model& m) {
    if (!m.snapshot || !m.snapshot->popup || m.snapshot->minibuffer) return std::nullopt;
    const auto& p = *m.snapshot->popup;
    CompletionPopup out{.selected = p.selected - p.offset, .offset = 0, .rows = static_cast<int>(p.rows.size())};
    for (const auto& r : p.rows) {
        using K = CompletionKind;
        const K kind = r.kind == "function" || r.kind == "method" || r.kind == "constructor" ? K::function
                     : r.kind == "variable" || r.kind == "constant" || r.kind == "value"     ? K::variable
                     : r.kind == "class" || r.kind == "struct" || r.kind == "interface" ||
                               r.kind == "enum" || r.kind == "type-parameter"               ? K::type
                     : r.kind == "keyword"                                                    ? K::keyword
                     : r.kind == "snippet"                                                    ? K::snippet
                     : r.kind == "field" || r.kind == "property" || r.kind == "enum-member"  ? K::field
                     : r.kind == "module" || r.kind == "file" || r.kind == "folder"          ? K::module
                                                                                              : K::text;
        out.items.push_back({.label = r.text, .kind = kind, .annotation = r.detail});
    }
    return out;
}

std::optional<FindBar> engine_find_bar(const Model& m) {
    if (!m.snapshot || !m.snapshot->find || !beginner(m)) return std::nullopt;
    const auto& f = *m.snapshot->find;
    FindBar b{.query = f.query, .cursor = col_count(f.query), .current = f.current, .total = f.total,
              .failing = f.failing, .replace = f.replace};
    return b;
}

void send_frame_size(const Model& m) {
    if (!g_engine || m.look.cell_w <= 0 || m.look.line_h <= 0) return;
    // the frame, and the text columns decode_wanted measured once laid out
    const int cols = std::max(10, static_cast<int>(m.size.x / m.look.cell_w));
    const int lines = std::max(4, static_cast<int>(m.size.y / m.look.line_h));
    g_engine->resize(cols, lines, m.text_cols > 0 ? m.text_cols : -1, m.text_left);
}

namespace {

[[nodiscard]] std::string lisp_str(std::string_view v) {
    std::string s = "\"";
    for (const char c : v) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

[[nodiscard]] std::string click_form(WindowId id, Pos p, const char* fn, std::string_view extra = {}) {
    return "(" + std::string(fn) + " " + std::to_string(std::to_underlying(id)) + " " + std::to_string(p.line) + " " +
           std::to_string(p.col) + (extra.empty() ? "" : " ") + std::string(extra) + ")";
}

/// The tab under a tab target: (window, index) → buffer name.
[[nodiscard]] const std::string* tab_name(const Model& m, WindowId wid, int index) {
    const Window* w = find_window(m.tree, wid);
    if (!w || !w->tabs || index < 0 || index >= static_cast<int>(w->tabs->size())) return nullptr;
    return &(*w->tabs)[static_cast<std::size_t>(index)].name;
}

} // namespace

bool engine_press(Model& m, std::uint64_t node, mayag::Vec2 local, mayag::MouseButton button, mayag::Mods mods) {
    if (!on_engine(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (const auto* ta = std::get_if<target::TextArea>(&*t)) {
        Window* w = window(m, ta->window);
        if (!w) return true;
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, w->vp.display.get(), w->vp.left_margin);
        switch (button) {
            case mayag::MouseButton::left:
                // ⌘-click (a Mac) or Ctrl-click: go to the definition, as every editor does
                if (m.keymap == mayag::Keymap::mac ? mods.super : mods.ctrl) {
                    g_engine->post(click_form(ta->window, pos, "eemacs-definition-at"));
                    return true;
                }
                if (mods.alt && beginner(m)) {   // Alt+click: another cursor (Option on a Mac)
                    g_engine->post(click_form(ta->window, pos, "eemacs-mc-add-at"));
                    return true;
                }
                m.grab = grab::Select{ta->window, pos};
                g_engine->post(click_form(ta->window, pos, "eemacs-click"));
                return true;
            case mayag::MouseButton::middle:   // X11's paste-at-click (mouse-yank-at-point: at point)
                g_engine->post(click_form(ta->window, pos, "eemacs-middle-click"));
                return true;
            default:
                // right: with context-menu-mode Lisp builds the menu (context-menu-functions);
                // otherwise the frame's own context menu, whose items run Lisp commands
                if (m.snapshot && m.snapshot->context_menu_mode) {
                    m.lisp_menu_title.reset();   // at the pointer
                    g_engine->post(click_form(ta->window, pos, "eemacs-context-menu"));
                    return true;
                }
                g_engine->post(click_form(ta->window, pos, "eemacs-click"));
                return false;
        }
    }
    if (const auto* gu = std::get_if<target::Gutter>(&*t)) {   // a line number: select the line
        Window* w = window(m, gu->window);
        if (!w || button != mayag::MouseButton::left) return false;
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, w->vp.display.get(), w->vp.left_margin);
        m.grab = grab::Select{gu->window, Pos{pos.line, 0}, true};
        g_engine->post(click_form(gu->window, pos, "eemacs-select-word-or-line", "3"));
        return true;
    }
    if (const auto* sb = std::get_if<target::ScrollBar>(&*t)) {   // jump the view there; Lisp follows
        m.grab = grab::Thumb{sb->window};
        return engine_drag(m, local);
    }
    return false;
}

bool engine_click(Model& m, std::uint64_t node, mayag::Vec2 local, int count, mayag::MouseButton button) {
    if (!on_engine(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (const auto* ta = std::get_if<target::TextArea>(&*t)) {
        Window* w = window(m, ta->window);
        if (!w || button != mayag::MouseButton::left) return true;
        if (count >= 2) {
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, w->vp.display.get(), w->vp.left_margin);
            g_engine->post(click_form(ta->window, pos, "eemacs-select-word-or-line", count == 2 ? "2" : "3"));
        } else {
            // a click, not a drag: on a link (a button, a help reference, a dired
            // file, an org link) Lisp's keymaps there decide what it does
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, w->vp.display.get(), w->vp.left_margin);
            g_engine->post(click_form(ta->window, pos, "eemacs-click-follow"));
        }
        return true;   // a single click already moved point on press
    }
    if (const auto* cd = std::get_if<target::Candidate>(&*t)) {
        g_engine->post(std::string(count >= 2 ? "(eemacs-complete-accept " : "(eemacs-complete-select ") +
                       std::to_string(cd->index) + ")");
        return true;
    }
    if (const auto* pi = std::get_if<target::PopupItem>(&*t); pi && m.snapshot && m.snapshot->popup) {
        // the completion popup: a click inserts that candidate
        g_engine->post("(eemacs-popup-insert " + std::to_string(m.snapshot->popup->offset + pi->index) + ")");
        return true;
    }
    if (const auto* fp = std::get_if<target::FormatLinePart>(&*t)) {
        // Lisp's mode/header line: its local-map's [mode-line mouse-N] binding runs
        const char* b = button == mayag::MouseButton::right ? "mouse-3" : button == mayag::MouseButton::middle ? "mouse-2" : "mouse-1";
        g_engine->post("(eemacs-format-line-click " + std::to_string(std::to_underlying(fp->window)) +
                       (fp->header == 2 ? " 'tab-line " : fp->header == 1 ? " 'header-line " : " 'mode-line ") + std::to_string(fp->charpos) + " '" + b + ")");
        return true;
    }
    if (const auto* seg = std::get_if<target::ModeLineSeg>(&*t)) {
        const char* name = nullptr;
        switch (seg->seg) {
            case ModeSeg::buffer:      name = "buffer"; break;
            case ModeSeg::major_mode:  name = "major_mode"; break;
            case ModeSeg::minor_modes: name = "minor_modes"; break;
            case ModeSeg::vc:          name = "vc"; break;
            case ModeSeg::encoding:    name = "encoding"; break;
            default: return false;   // position (line numbers), problems: the frame's
        }
        g_engine->post("(eemacs-mode-line-click " + std::to_string(std::to_underlying(seg->window)) + " '" + name + ")");
        return true;
    }
    if (const auto* cr = std::get_if<target::HeaderCrumb>(&*t)) {
        const Window* w = find_window(m.tree, cr->window);
        if (!w) return true;
        std::string dir = "nil";
        if (cr->index < w->buffer.dirs.size() && g_project) {
            auto p = g_project->root();
            for (std::size_t i = 0; i <= cr->index; ++i) p /= w->buffer.dirs[i];
            dir = lisp_str(p.string() + "/");
        }
        g_engine->post("(eemacs-crumb-click " + std::to_string(std::to_underlying(cr->window)) + " " + dir + ")");
        return true;
    }
    if (const auto* wt = std::get_if<target::Tab>(&*t)) {   // a workspace tab: tab-bar in Lisp
        g_engine->post(std::string("(eemacs-workspace '") + (button == mayag::MouseButton::middle ? "close " : "select ") +
                       std::to_string(wt->index) + ")");
        return true;
    }
    if (const auto* wc = std::get_if<target::TabClose>(&*t)) {
        g_engine->post("(eemacs-workspace 'close " + std::to_string(wc->index) + ")");
        return true;
    }
    const auto tab = [&](WindowId wid, int index, bool close) {
        if (const auto* name = tab_name(m, wid, index))
            g_engine->post("(eemacs-tab " + std::to_string(std::to_underlying(wid)) + " " + lisp_str(*name) +
                           (close ? " t)" : ")"));
        return true;
    };
    if (const auto* bt = std::get_if<target::BufferTab>(&*t))
        return tab(bt->window, bt->index, button == mayag::MouseButton::middle);
    if (const auto* bc = std::get_if<target::BufferTabClose>(&*t)) return tab(bc->window, bc->index, true);
    return false;
}

bool engine_drag(Model& m, mayag::Vec2 local) {
    if (!on_engine(m) || !g_engine) return false;
    if (const auto* th = std::get_if<grab::Thumb>(&m.grab)) {
        // the scroll bar is the view's; Lisp follows so redisplay agrees with it
        Window* w = window(m, th->window);
        if (!w) return true;
        const auto bar = ScrollBar{.look = m.look, .total_lines = w->vp.text->line_count(),
                                   .height_px = TextArea::view_height(w->vp)};
        w->vp.pos = eemacs::core::LineScroll::at_progress(bar.progress_for(local.y), bar.total_lines, m.look.line_h);
        g_engine->post("(eemacs-scroll-to " + std::to_string(std::to_underlying(th->window)) + " " +
                       std::to_string(w->vp.pos.top) + ")");
        return true;
    }
    const auto* s = std::get_if<grab::Select>(&m.grab);
    if (!s) return false;
    Window* w = window(m, s->window);
    if (!w) return true;
    // past the top or bottom edge: scroll toward the pointer while selecting
    const float vh = TextArea::view_height(w->vp);
    if (local.y < 0) TextArea::scroll(w->vp, -m.look.line_h, m.look);
    else if (local.y > vh) TextArea::scroll(w->vp, m.look.line_h, m.look);
    Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local, w->vp.display.get(), w->vp.left_margin);
    if (s->anchor.col == 0 && s->lines) pos = Pos{pos.line + (pos.line >= s->anchor.line ? 1 : 0), 0};   // whole lines
    g_engine->post(click_form(s->window, pos, "eemacs-click", "t"));
    return true;
}

bool engine_command(Model& m, eemacs::core::Command c) {
    if (!on_engine(m) || !g_engine) return false;
    using C = eemacs::core::Command;
    switch (c) {
        // workspace tabs are Lisp's tab-bar (each keeps its own windows)
        case C::new_tab:          g_engine->post("(eemacs-workspace 'new)"); return true;
        case C::close_tab:        g_engine->post("(call-interactively 'tab-close)"); return true;
        case C::next_tab:         g_engine->post("(call-interactively 'tab-next)"); return true;
        case C::prev_tab:         g_engine->post("(call-interactively 'tab-previous)"); return true;
        case C::close_other_tabs: g_engine->post("(call-interactively 'tab-close-other)"); return true;
        // the frame's chrome over every window: settings, so they survive Lisp's window changes
        case C::toggle_tab_line:
            set_setting(m, eemacs::core::Setting::file_tabs, !m.file_tabs);
            return true;
        case C::toggle_header_line:
            set_setting(m, eemacs::core::Setting::breadcrumbs, !m.breadcrumbs);
            return true;
        // what the frontend draws or configures: not buffer state
        case C::load_theme: case C::next_theme: case C::toggle_line_numbers: case C::toggle_hl_line:
        case C::toggle_scroll_bar: case C::toggle_sidebar: case C::toggle_indent_guides: case C::toggle_sideline:
        case C::toggle_profile: case C::choose_setup:
        case C::describe_mouse: case C::about: case C::filter_tree:
            return false;
        default: break;
    }
    const std::string sym(eemacs::core::info(c).name);
    // a click isn't a key: nothing should wait on a pending prefix
    m.open_menu.reset();
    m.menu_sel.reset();
    m.overlay = overlay::None{};
    // the start page and Settings are buffers in Lisp's windows, drawn as pages
    if (c == C::welcome) { g_engine->post("(eemacs-show-page \"Welcome\")"); return true; }
    if (c == C::settings) { g_engine->post("(eemacs-show-page \"Settings\")"); return true; }
    g_engine->post("(if (commandp '" + sym + ") (call-interactively '" + sym +
                   ") (message \"%s isn't available yet\" '" + sym + "))");
    return true;
}

bool engine_wheel(Model& m, std::uint64_t node, mayag::Vec2 delta) {
    if (!on_engine(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (std::holds_alternative<target::Candidate>(*t) || std::holds_alternative<target::Minibuffer>(*t)) {
        if (delta.y != 0) g_engine->post(delta.y > 0 ? "(eemacs-complete-previous)" : "(eemacs-complete-next)");
        return true;
    }
    const auto* ta = std::get_if<target::TextArea>(&*t);
    if (!ta) return false;
    Window* w = window(m, ta->window);
    if (!w) return true;
    if (w->page || is_page(w->buffer.name)) {   // a rendered page scrolls in pixels; not buffer state
        w->vp.scroll->scroll_by(delta);
        return true;
    }
    TextArea::scroll(w->vp, -delta.y, m.look);
    // Lisp's window-start follows, so C-v and redisplay agree with the view
    g_engine->post("(eemacs-scroll-to " + std::to_string(std::to_underlying(ta->window)) + " " +
                   std::to_string(w->vp.pos.top) + ")");
    return true;
}

} // namespace eemacs::app
