// live — snapshots in, keys / wheel / clicks / frame size out (live.hpp).

#include "live/live.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include <maya/core/hit.hpp>
#include <maya/device/theme_canvas.hpp>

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
    // nerd-font icons, like the rest of the terminal chrome: search, folder, files, columns, gear, branch
    const std::string_view icons[] = {glyph::search, "\uf07c", "\uf0c5", "\uf0db", "\uf013", glyph::branch};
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
        w.buffer.dirs = plan.dirs;
        {
            auto txt = std::make_shared<Text>(*Text::of(b->doc));
            txt->faces = s.faces;   // faces Lisp named in the runs
            w.vp.text = std::move(txt);
        }
        w.tabs.reset();
        w.header_line = !plan.page && !plan.utility;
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
        }
        w.lisp_mode_line = v->mode_line;   // customized formats: Lisp's own lines
        w.lisp_header_line = v->header_line;
        w.lisp_tab_line = v->tab_line;
        w.faces = s.faces;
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
        return p;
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
    p.list.rows = std::max(1, std::min<int>(9, static_cast<int>(p.list.candidates.size()) +
                                                  (p.list.candidates.empty() ? 1 : 0)));
    return p;
}

} // namespace

/// Lisp asked the frame for something of its own (`eemacs--run-in-frontend'):
/// "display SYMBOL=INDEX ...", the Settings page's choices the frame draws.
void frontend_asked(std::string_view what) {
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
    std::string lisp = "(progn " +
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
    f.child_frames = m.child_frames;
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

bool frame_owns_keys(const Model& m) noexcept { return m.snapshot && m.snapshot->lisp_menu; }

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
    if (!m.snapshot || !m.snapshot->lisp_menu) return;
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

void send_key(const maya::KeyEvent& k) {
    if (!g_engine) return;
    eemacs::core::KeyMods mods{.ctrl = k.mods.ctrl, .meta = k.mods.alt, .shift = k.mods.shift, .super = k.mods.super_};
    if (const auto* sk = std::get_if<maya::SpecialKey>(&k.key)) {
        if (const auto key = eemacs::core::make_key(named_of(*sk), 0, mods)) g_engine->send(*key);
        return;
    }
    char32_t c = std::get<maya::CharKey>(k.key).codepoint;
    if (c >= 0x01 && c <= 0x1a && !mods.ctrl) {   // a control byte: C-letter
        mods.ctrl = true;
        c = U'a' + (c - 1);
    }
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
            else scroll_view(*w, ScrollBar::top_for(y - bar->y, w->vp.text->line_count(), bar->h));
            return;
        }
        const Window* w = find_window(m.tree, wid(m.press.window));
        const auto rect = maya::hit_rect(encode(target::TextArea{wid(m.press.window)}));
        if (!w || !rect) { m.press.down = false; return; }
        const Cell c{std::clamp(x - rect->x, 0, std::max(0, rect->w - 1)), std::clamp(y - rect->y, 0, std::max(0, rect->h - 1))};
        const Pos p = TextArea::pos_at(*w->vp.text, w->vp.top, w->vp.hscroll, c);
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
    if (const auto* seg = std::get_if<target::ModeLineSeg>(&*t); seg && !wheel) {
        g_engine->post(mouse::mode_line_segment(std::to_underlying(seg->window), segment_name(seg->seg)));
        return;
    }
    if (const auto* sb = std::get_if<target::ScrollBar>(&*t); sb && !wheel) {
        const auto rect = maya::hit_rect(*hit);
        if (Window* w = find_window(m.tree, sb->window); w && rect) {
            m.press = Model::Press{.window = std::to_underlying(sb->window), .down = true, .bar = true};
            scroll_view(*w, ScrollBar::top_for(y - rect->y, w->vp.text->line_count(), rect->h));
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
        if (Window* w = over ? find_window(m.tree, *over) : nullptr)
            scroll_view(*w, w->vp.top + (e.button == maya::MouseButton::ScrollUp ? -mouse::kWheelLines : mouse::kWheelLines));
        return;
    }
    const auto* ta = std::get_if<target::TextArea>(&*t);
    if (!ta) return;
    const Window* w = find_window(m.tree, ta->window);
    const auto rect = maya::hit_rect(*hit);
    if (!w || !rect) return;
    const int id = std::to_underlying(ta->window);
    const Pos p = TextArea::pos_at(*w->vp.text, w->vp.top, w->vp.hscroll, Cell{x - rect->x, y - rect->y});
    if (e.button == maya::MouseButton::Left) {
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

} // namespace live
