// demo — live mode: snapshots in, keys out.

#include "demo/live.hpp"

#include <map>

#include "demo/commands.hpp"

namespace demo {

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

/// The window a new Lisp window copies its look from (line numbers, guides).
[[nodiscard]] Window like_any(const WindowNode& tree) {
    std::optional<Window> w;
    for_each_window(tree, [&](const Window& x) { if (!w) w = x; });
    Window t = w ? *w : Window{};
    t.page.reset();
    t.tabs.reset();
    t.vp = Viewport{};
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
        // keep the proportions of a split that is still there
        if (const auto* prev = split_in(old, sp.id); prev && prev->children.size() == sp.children.size())
            sp.weights = prev->weights;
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
        w.buffer = BufferInfo{};   // only what Lisp says: no symbol, branch or problems yet (M4)
        w.buffer.name = b->name;
        w.buffer.modified = b->modified;
        w.buffer.readonly = b->read_only;
        w.buffer.major_mode = b->mode;
        if (!b->file.empty()) {
            const std::filesystem::path p(b->file);
            if (p.has_parent_path() && p.parent_path().has_filename())
                w.buffer.dirs.push_back(p.parent_path().filename().string());
        }
        w.vp.text = Text::of(b->doc);
        const Pos point = pos_of(v->point);
        const bool moved = !same_buffer || prev->vp.point != point;
        w.vp.point = point;
        if (v->mark) w.vp.mark = pos_of(*v->mark);
        else w.vp.mark.reset();
        if (!same_buffer) {   // a new buffer here: start at Lisp's window-start
            w.vp.scroll = std::make_shared<mayag::ScrollState>();
            w.vp.pos = {};
            w.vp.pos.to(v->start_line, w.vp.text->line_count());
            w.vp.decorations = {};
            w.vp.diagnostics.clear();
            w.vp.fringe.clear();
        }
        if (moved) TextArea::reveal(w.vp, m.look);   // follow point, not the wheel
        return w;
    }
};

} // namespace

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
    m.live = snap;
    const auto& s = *snap;
    Build b{m, s, m.tree, like_any(m.tree)};
    m.tree = b.node(s.layout);
    m.selected = WindowId{static_cast<std::uint16_t>(s.selected)};
    m.minibuffer.reset();   // the engine's minibuffer is drawn from the snapshot
    // the file tabs (tab-line-mode): every file buffer, the shown one current
    std::vector<TabLine::Tab> tabs;
    for (const auto& t : s.tabs) tabs.push_back({t.name, t.modified});
    for_each_window(m.tree, [&](Window& w) {
        if (tabs.empty()) {
            w.tabs.reset();
            return;
        }
        w.tabs = tabs;
        w.current_tab = -1;
        for (std::size_t i = 0; i < tabs.size(); ++i)
            if (tabs[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
    });
}

EchoState live_echo(const Model& m) {
    const auto& s = *m.live;
    if (s.minibuffer)
        return echo::Prompt{.minibuffer = Minibuffer{.prompt = s.minibuffer->prompt,
                                                     .input = s.minibuffer->input,
                                                     .cursor = s.minibuffer->cursor}};
    if (s.echo.empty()) return echo::Idle{};
    return echo::Message{echo::Severity::info, s.echo};
}

void send_frame_size(const Model& m) {
    if (!g_engine || m.look.cell_w <= 0 || m.look.line_h <= 0) return;
    const int cols = std::max(10, static_cast<int>(m.size.x / m.look.cell_w));
    const int lines = std::max(4, static_cast<int>(m.size.y / m.look.line_h));
    g_engine->resize(cols, lines);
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

bool live_press(Model& m, std::uint64_t node, mayag::Vec2 local, mayag::MouseButton button) {
    if (!live(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (const auto* ta = std::get_if<target::TextArea>(&*t)) {
        Window* w = window(m, ta->window);
        if (!w || button != mayag::MouseButton::left) return true;
        const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local);
        m.grab = grab::Select{ta->window, pos};
        g_engine->post(click_form(ta->window, pos, "eemacs-click"));
        return true;
    }
    return false;
}

bool live_click(Model& m, std::uint64_t node, mayag::Vec2 local, int count, mayag::MouseButton button) {
    if (!live(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    if (const auto* ta = std::get_if<target::TextArea>(&*t)) {
        Window* w = window(m, ta->window);
        if (!w || button != mayag::MouseButton::left) return true;
        if (count >= 2) {
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local);
            g_engine->post(click_form(ta->window, pos, "eemacs-select-word-or-line", count == 2 ? "2" : "3"));
        }
        return true;   // a single click already moved point on press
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

bool live_drag(Model& m, mayag::Vec2 local) {
    if (!live(m) || !g_engine) return false;
    const auto* s = std::get_if<grab::Select>(&m.grab);
    if (!s) return false;
    Window* w = window(m, s->window);
    if (!w) return true;
    const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, local);
    g_engine->post(click_form(s->window, pos, "eemacs-click", "t"));
    return true;
}

bool live_wheel(Model& m, std::uint64_t node, mayag::Vec2 delta) {
    if (!live(m) || !g_engine) return false;
    const auto t = decode(node);
    if (!t) return false;
    const auto* ta = std::get_if<target::TextArea>(&*t);
    if (!ta) return false;
    Window* w = window(m, ta->window);
    if (!w) return true;
    TextArea::scroll(w->vp, -delta.y, m.look);
    // Lisp's window-start follows, so C-v and redisplay agree with the view
    g_engine->post("(eemacs-scroll-to " + std::to_string(std::to_underlying(ta->window)) + " " +
                   std::to_string(w->vp.pos.top) + ")");
    return true;
}

} // namespace demo
