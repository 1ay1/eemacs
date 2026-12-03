// live — snapshots in, keys / wheel / clicks / frame size out (live.hpp).

#include "live/live.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include <maya/core/hit.hpp>

#include <eemacs/core/frame_plan.hpp>
#include <eemacs/core/line_scroll.hpp>

namespace live {

namespace {

using eemacs::core::BufferView;
using P = eemacs::core::MinibufferPlace;

[[nodiscard]] Pos pos_of(eemacs::core::TextPos p) noexcept { return {p.line, p.col}; }

[[nodiscard]] WindowId wid(int id) noexcept { return WindowId{static_cast<std::uint16_t>(id)}; }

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
        if (plan.page) {
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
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
        if (moved) {   // follow point, not the wheel: the same rule as the GUI (core)
            const auto r = maya::hit_rect(encode(target::TextArea{w.id}));
            eemacs::core::LineScroll ls{.top = w.vp.top};
            ls.reveal(point.line, r ? r->h : 20, w.vp.text->line_count());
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

} // namespace

void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> snap) {
    if (!snap) return;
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
    m.echo = echo_of(s);
}

Frame frame(const Model& m) {
    Frame f;
    f.windows.root = m.tree;
    f.echo.state = m.echo;
    f.child_frames = m.child_frames;
    return f;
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

void send_mouse(const Model& m, const maya::MouseEvent& e) {
    if (!g_engine || !m.snapshot) return;
    const int x = e.x.value - 1, y = e.y.value - 1;   // SGR is 1-based
    const auto hit = maya::hit_test(x, y);
    const auto t = hit ? decode(*hit) : std::nullopt;
    const auto* ta = t ? std::get_if<target::TextArea>(&*t) : nullptr;
    if (!ta) return;
    const Window* w = find_window(m.tree, ta->window);
    const auto rect = maya::hit_rect(*hit);
    if (!w || !rect) return;
    const std::string id = std::to_string(std::to_underlying(ta->window));
    if (e.kind == maya::MouseEventKind::Press &&
        (e.button == maya::MouseButton::ScrollUp || e.button == maya::MouseButton::ScrollDown)) {
        const int top = std::max(0, w->vp.top + (e.button == maya::MouseButton::ScrollUp ? -3 : 3));
        g_engine->post("(eemacs-scroll-to " + id + " " + std::to_string(top) + ")");
    } else if (e.kind == maya::MouseEventKind::Press && e.button == maya::MouseButton::Left) {
        const Pos p = TextArea::pos_at(*w->vp.text, w->vp.top, w->vp.hscroll, Cell{x - rect->x, y - rect->y});
        g_engine->post("(eemacs-click " + id + " " + std::to_string(p.line) + " " + std::to_string(p.col) + ")");
    }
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
