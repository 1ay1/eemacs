// eemacs::app — the browser's glue (web.hpp).

#include "editor/web.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

#include <eemacs/core/mouse.hpp>

#include "editor/backend.hpp"
#include "editor/fonts.hpp"
#include "editor/web_fonts.hpp"
#include "editor/web_tab.hpp"

namespace eemacs::app {

namespace {

using eemacs::core::mouse::lisp_str;

float       g_dpi = 1.0f;        // the window's, as last drawn
std::string g_over;              // the tab the pointer is over
bool        g_space_sent = false;   // Shift+Space went to the page as a key: the space typed after it is that key's
/// A press that isn't over yet: where, and what it holds.
struct Held { std::string tab; int count = 1; std::string mods = "nil"; bool bar = false; float grip = 0; };
std::optional<Held> g_held;

[[nodiscard]] std::string xy(mayag::Vec2 v) { return std::to_string(v.x) + " " + std::to_string(v.y); }
[[nodiscard]] std::string mods_form(const mayag::Mods& k) {
    std::string s;
    if (k.ctrl) s += " control";
    if (k.shift) s += " shift";
    if (k.alt) s += " meta";
    if (k.super) s += " super";
    return s.empty() ? "nil" : "(" + s.substr(1) + ")";
}
void to_engine(const std::string& form) {
    if (g_engine) g_engine->post(form);
}

[[nodiscard]] std::optional<WindowId> page_window(const Model& m, std::uint64_t node) {
    const auto t = decode(node);
    const auto* ta = t ? std::get_if<target::TextArea>(&*t) : nullptr;
    if (ta == nullptr || web_tab_of(m, ta->window).empty()) return std::nullopt;
    return ta->window;
}

/// The page's scroll bar: where its thumb is, in the pane.
struct Bar { float y = 0, h = 0, room = 0, most = 0; };
[[nodiscard]] std::optional<Bar> bar_of(const web::Tab& t) {
    if (!t.scene) return std::nullopt;
    const auto it = t.scrolls.find(0);
    const mayag::Vec2 thumb = eemacs::gui::web_thumb(t.size.y, t.scene->height, it == t.scrolls.end() ? 0.0f : it->second.y);
    if (thumb.y <= 0) return std::nullopt;
    return Bar{thumb.x, thumb.y, t.size.y - thumb.y, t.scene->height - t.size.y};
}
/// A place in the pane, as the page counts it (a page shown larger has fewer of its own pixels in sight).
[[nodiscard]] mayag::Vec2 in_page(const web::Tab* t, mayag::Vec2 v) {
    const float z = t != nullptr && t->zoom > 0 ? t->zoom : 1.0f;
    return {v.x / z, v.y / z};
}
void scroll_to(const std::string& tab, web::Tab& t, int id, mayag::Vec2 to) {
    t.scrolls[id] = to;
    web::tell(tab, "(scroll " + std::to_string(id) + " " + xy(to) + ")");
}

/// Where a picture is kept in Model::pictures: its key (a tab's own numbers
/// start over in the next), and the size it is made for (0: as it is).
struct Shown { std::uint64_t key = 0; int w = 0, h = 0; };
[[nodiscard]] Shown shown_as(const std::string& tab, const web::Tab& t, const eemacs::gui::WebOp& o) {
    using K = eemacs::gui::WebOp::Kind;
    const auto px = [](double v) { return std::clamp(static_cast<int>(std::lround(v * static_cast<double>(g_dpi))), 1, 4096); };
    const auto level = static_cast<std::uint64_t>(o.kind == K::mask ? 0.0f : o.under * 16) * 0x9E3779B97F4A7C15ull;   // (made for what is under it)
    if (o.kind == K::svg) return {o.picture ^ level, px(o.n[3]), px(o.n[4])};
    const auto it = t.pictures.find(o.picture);
    const std::uint64_t key = (std::hash<std::string>{}(tab + (o.kind == K::mask ? '#' : ' ') + std::to_string(o.picture) + (it == t.pictures.end() ? "" : it->second.file)) ^ level) | 1ull << 62;
    if (it != t.pictures.end() && it->second.type == "svg") return {key, px(o.n[8]), px(o.n[9])};
    return {key, 0, 0};
}

} // namespace

std::string_view web_tab_of(const Model& m, WindowId id) {
    if (!on_engine(m) || !m.snapshot) return {};
    const auto* v = m.snapshot->window(std::to_underlying(id));
    if (v == nullptr || !v->web || v->web->tab.empty()) return {};
    return v->web->tab;
}

bool web_at(const Model& m, std::uint64_t node) { return page_window(m, node).has_value(); }

void web_decorate(const Model& m, Window& w) {
    const std::string tab(web_tab_of(m, w.id));
    eemacs::gui::WebView v;
    if (web::Tab* t = web::find(tab)) {
        const float dpi = mayag::ctx().dpi_scale;
        const mayag::Vec2 full = w.vp.scroll ? w.vp.scroll->viewport : mayag::Vec2{};
        const mayag::Vec2 pane = in_page(t, full);   // what the page lays itself out in
        if (pane.x > 0 && pane.y > 0 && (pane.x != t->size.x || pane.y != t->size.y || dpi != g_dpi)) {
            t->size = pane;
            g_dpi = dpi;
            const auto bg = current_theme(m).bg_window;
            const bool dark = 0.299f * bg.c0 + 0.587f * bg.c1 + 0.114f * bg.c2 < 0.5f;
            web::tell(tab, "(size " + xy(pane) + (dark ? " t " : " nil ") + std::to_string(dpi * t->zoom) + ")");
        }
        v.scene = t->scene;
        v.scrolls = t->scrolls;
        v.pane = pane;
        v.zoom = t->zoom;
        v.shape = t->shape;
        v.status = t->over;
        v.texture = [&m, tab, t](const eemacs::gui::WebOp& o) -> std::uint32_t {
            const Shown s = shown_as(tab, *t, o);
            const auto it = m.pictures.find({s.key, s.w, s.h});
            return it == m.pictures.end() ? 0u : it->second.handle;
        };
        // (a face whose role another page took meanwhile is asked for again)
        v.face = [](std::string_view css) {
            const mayag::FontFamily f = web_face(css);
            if (web_faces_waiting()) web::wake();
            return f;
        };
        v.baseline = &first_baseline;
    }
    w.web_view = std::move(v);
    w.lisp_mode_line.reset();
}

bool web_zoom(Model& m, int by) {
    web::Tab* t = web::find(web_tab_of(m, m.selected));
    if (t == nullptr) return false;
    static constexpr float kSteps[] = {0.5f, 0.67f, 0.8f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f};
    int i = 4;
    for (int k = 0; k < static_cast<int>(std::size(kSteps)); ++k)
        if (std::abs(kSteps[k] - t->zoom) < std::abs(kSteps[i] - t->zoom)) i = k;
    i = by == 0 ? 4 : std::clamp(i + by, 0, static_cast<int>(std::size(kSteps)) - 1);
    if (kSteps[i] == t->zoom) return true;
    t->zoom = kSteps[i];
    t->size = {};   // the page is told its new room (web_decorate)
    message(m, std::to_string(static_cast<int>(std::lround(t->zoom * 100))) + "%", echo::Severity::hint);
    return true;
}

std::optional<Cmd> web_key(Model& m, const mayag::KeyEvent& k) {
    const std::string tab(web_tab_of(m, m.selected));
    if (tab.empty() || (m.snapshot && m.snapshot->minibuffer) || web::find(tab) == nullptr) return std::nullopt;
    if (m.snapshot && m.snapshot->find) return std::nullopt;   // finding in the page: the keys are the find bar's (Lisp's)
    using K = mayag::Key;
    const bool c = m.keymap == mayag::Keymap::mac ? k.mods.super : k.mods.ctrl;
    if (c && !k.mods.alt && !k.mods.shift) switch (k.key) {
        case K::c: case K::insert: web::tell(tab, "(copy)"); return Cmd{};
        case K::x: web::tell(tab, "(cut)"); return Cmd{};
        case K::a: web::tell(tab, "(select-all)"); return Cmd{};
        case K::z: web::tell(tab, "(key ?z (control))"); return Cmd{};
        case K::v: return Cmd{mayag::ReadClipboard<Msg>{[tab](std::string s) -> Msg { return ShellPaste{tab, std::move(s), {}}; }}};
        default: break;
    }
    if (k.mods.alt || k.mods.super) return std::nullopt;   // Alt+Left and the like: the editor's
    const char* name = nullptr;
    switch (k.key) {
        case K::enter: name = "return"; break;
        case K::tab: if (k.mods.ctrl) return std::nullopt; name = k.mods.shift ? "backtab" : "tab"; break;
        case K::backspace: name = "backspace"; break;
        case K::del: name = "delete"; break;
        case K::escape: name = "escape"; break;
        case K::up: name = "up"; break;
        case K::down: name = "down"; break;
        case K::left: name = "left"; break;
        case K::right: name = "right"; break;
        case K::home: name = "home"; break;
        case K::end: name = "end"; break;
        case K::page_up: if (k.mods.ctrl) return std::nullopt; name = "prior"; break;
        case K::page_down: if (k.mods.ctrl) return std::nullopt; name = "next"; break;
        default: break;
    }
    if (name != nullptr) {
        web::tell(tab, std::string("(key ") + name + " " + mods_form(k.mods) + ")");
        return Cmd{};
    }
    if (k.mods.ctrl || (k.key >= K::f1 && k.key <= K::f12)) return std::nullopt;   // the editor's own
    if (k.key == K::space && k.mods.shift) {   // Shift+Space is a page up: its text alone wouldn't say Shift was down
        web::tell(tab, "(key 32 (shift))");
        g_space_sent = true;
    }
    return Cmd{};   // a letter comes as text
}

bool web_text(Model& m, std::string_view text) {
    const std::string tab(web_tab_of(m, m.selected));
    if (tab.empty() || (m.snapshot && m.snapshot->minibuffer) || web::find(tab) == nullptr) return false;
    if (m.snapshot && m.snapshot->find) return false;
    if (std::exchange(g_space_sent, false) && text == " ") return true;   // (web_key sent it, with its Shift)
    web::tell(tab, "(text " + lisp_str(text) + ")");
    return true;
}

bool web_press(Model& m, const mayag::Pressed& p) {
    const auto id = page_window(m, p.node);
    if (!id) return false;
    const std::string tab(web_tab_of(m, *id));
    if (m.selected != *id) to_engine("(eemacs-focus-pane " + std::to_string(std::to_underlying(*id)) + ")");
    web::Tab* t = web::find(tab);
    if (t == nullptr) return true;
    const int b = p.button == mayag::MouseButton::left ? 0 : p.button == mayag::MouseButton::middle ? 1 : 2;
    g_held = Held{tab, p.count, mods_form(p.mods), false, 0};
    const mayag::Vec2 at = in_page(t, p.local);
    if (const auto bar = bar_of(*t); bar && b == 0 && at.x > t->size.x - 12 / t->zoom) {
        g_held->bar = true;
        const bool on = at.y >= bar->y && at.y <= bar->y + bar->h;
        g_held->grip = on ? at.y - bar->y : bar->h / 2;
        if (!on) scroll_to(tab, *t, 0, {t->scrolls[0].x, std::clamp((at.y - bar->h / 2) / std::max(1.0f, bar->room), 0.0f, 1.0f) * bar->most});
        return true;
    }
    if (b == 2) m.lisp_menu_title.reset();   // the menu opens at the pointer
    web::tell(tab, "(down " + xy(at) + " " + std::to_string(b) + " " + std::to_string(p.count) + " " + g_held->mods + ")");
    if (b == 2) web::tell(tab, "(context " + xy(at) + " " + g_held->mods + ")");
    return true;
}

bool web_drag(Model& m, const mayag::Dragged& d) {
    const auto id = page_window(m, d.node);
    if (!id || !g_held) return id.has_value();
    web::Tab* t = web::find(g_held->tab);
    if (t == nullptr) return true;
    if (g_held->bar) {
        if (const auto bar = bar_of(*t))
            scroll_to(g_held->tab, *t, 0, {t->scrolls[0].x, std::clamp((in_page(t, d.local).y - g_held->grip) / std::max(1.0f, bar->room), 0.0f, 1.0f) * bar->most});
        return true;
    }
    web::tell(g_held->tab, "(drag " + xy(in_page(t, d.local)) + ")");
    return true;
}

bool web_release(Model& m, const mayag::Released& r) {
    const auto id = page_window(m, r.node);
    const auto held = std::exchange(g_held, std::nullopt);
    if (!id) return false;
    if (!held || held->bar) return true;
    const int b = r.button == mayag::MouseButton::left ? 0 : r.button == mayag::MouseButton::middle ? 1 : 2;
    web::tell(held->tab, "(up " + xy(in_page(web::find(held->tab), r.local)) + " " + std::to_string(b) + " " + std::to_string(held->count) + " " + held->mods + ")");
    return true;
}

bool web_wheel(Model& m, const mayag::Scrolled& s) {
    const auto id = page_window(m, s.node);
    if (!id) return false;
    const std::string tab(web_tab_of(m, *id));
    web::Tab* t = web::find(tab);
    if (t == nullptr || !t->scene) return true;
    const mayag::Vec2 by = in_page(t, {-s.delta.x, -s.delta.y}), at = in_page(t, s.local);
    const auto to = eemacs::gui::web_scroller_at(*t->scene, t->scrolls, t->size, at, by);
    const mayag::Vec2 was = t->scrolls[to.id];
    const mayag::Vec2 now{std::clamp(was.x + by.x, 0.0f, to.most.x), std::clamp(was.y + by.y, 0.0f, to.most.y)};
    web::tell(tab, "(wheel " + xy(at) + " " + xy(by) + " nil)");
    if (now.x != was.x || now.y != was.y) scroll_to(tab, *t, to.id, now);
    return true;
}

void web_moved(const Model& m, mayag::Vec2 at) {
    if (g_held) return;   // a drag says where it is
    std::string over;
    mayag::Vec2 local{};
    if (!m.open_menu && std::holds_alternative<overlay::None>(m.overlay))
        for_each_window(m.tree, [&](const Window& w) {
            const std::string_view tab = web_tab_of(m, w.id);
            const auto it = m.text_rects.find(std::to_underlying(w.id));
            if (tab.empty() || it == m.text_rects.end() || !it->second.ready()) return;
            const mayag::Rect r{it->second.position.target(), it->second.extent.target()};
            if (!r.contains(at)) return;
            over = tab;
            local = {at.x - r.origin.x, at.y - r.origin.y};
        });
    if (!g_over.empty() && g_over != over) web::tell(g_over, "(leave)");
    g_over = over;
    if (!over.empty()) web::tell(over, "(move " + xy(in_page(web::find(over), local)) + " nil)");
}

void web_asked(Model& m, std::string_view what, const std::string& tab, std::string_view rest) {
    const auto open = [&](std::string_view url) {
        if (!web::start(tab)) {
            to_engine("(eemacs--web-ended " + lisp_str(tab) + ")");
            return;
        }
        // the pane as it is now: the page is laid out for it once, not twice
        const Window* w = find_window(m.tree, m.selected);
        const mayag::Vec2 pane = w != nullptr && w->vp.scroll && w->vp.scroll->viewport.x > 0 ? w->vp.scroll->viewport : mayag::Vec2{1000, 700};
        const auto bg = current_theme(m).bg_window;
        web::tell(tab, "(size " + xy(pane) + (0.299f * bg.c0 + 0.587f * bg.c1 + 0.114f * bg.c2 < 0.5f ? " t " : " nil ") + std::to_string(g_dpi) + ")");
        web::tell(tab, "(open " + lisp_str(url) + ")");
    };
    if (what == "web-start") open(rest);
    else if (what == "web-end") web::end(tab);
    else if (what == "web-tell") web::tell(tab, std::string(rest));
    else if (what == "web-reload") {
        if (web::find(tab) != nullptr) web::tell(tab, "(reload)");
        else open(rest);
    }
}

Cmd web_settle(Model& m) {
    using What = web::Asked::What;
    for (const web::Asked& a : web::settle()) {
        const std::string tab = lisp_str(a.tab);
        const auto t = [](bool b) { return b ? " t" : " nil"; };
        switch (a.what) {
            case What::state:
                if (const web::Tab* w = web::find(a.tab))
                    to_engine("(eemacs--web-said " + tab + " " + lisp_str(w->url) + " " + lisp_str(w->title) + t(w->back) + t(w->forward) + t(w->loading) + ")");
                break;
            case What::menu: {
                std::string rows;
                for (const auto& r : a.rows) rows += "(" + lisp_str(r.text) + t(r.chosen) + t(r.off) + ")";
                m.lisp_menu_title.reset();
                to_engine("(eemacs--web-choose " + tab + " '(" + rows + "))");
                break;
            }
            case What::context:
                to_engine("(eemacs--web-context " + tab + " " + (a.text.empty() ? "nil" : lisp_str(a.text)) + " " + (a.more.empty() ? "nil" : lisp_str(a.more)) +
                          t(a.field) + ")");
                break;
            case What::copy: to_engine("(kill-new " + lisp_str(a.text) + ")"); break;
            case What::say: to_engine("(message \"%s\" " + lisp_str(a.text) + ")"); break;
            case What::open: to_engine("(eemacs--web-open " + lisp_str(a.text) + " t)"); break;
            case What::ended: to_engine("(eemacs--web-ended " + tab + ")"); break;
            case What::found: to_engine("(eemacs--web-found " + tab + " " + a.text + ")"); break;
            case What::key: break;
        }
    }
    // what the pages now shown need: pictures, each decoded once on a worker, and faces
    std::vector<std::string> tabs;
    if (m.snapshot)
        for_each_window(m.tree, [&](const Window& w) {
            if (const auto tab = web_tab_of(m, w.id); !tab.empty()) tabs.emplace_back(tab);
        });
    for (const std::string& tab : tabs) {
        const web::Tab* t = web::find(tab);
        if (t == nullptr || !t->scene) continue;
        for (const auto& o : t->scene->ops) {
            using K = eemacs::gui::WebOp::Kind;
            if (o.kind == K::text) (void)web_face(o.family);
            if (o.kind != K::image && o.kind != K::svg && o.kind != K::mask) continue;
            const Shown s = shown_as(tab, *t, o);
            const auto of = o.kind == K::svg ? t->pictures.end() : t->pictures.find(o.picture);
            const int version = of == t->pictures.end() ? 0 : of->second.version;
            if (const auto have = m.pictures.find({s.key, s.w, s.h}); have != m.pictures.end() && (have->second.version == version || have->second.coming)) continue;
            eemacs::core::ImageSpec spec;
            spec.key = s.key;
            spec.mask = o.kind == K::mask;
            spec.under = o.under;
            if (o.kind == K::svg) {
                spec.type = o.text.starts_with("gradient ") ? "gradient" : "svg";
                spec.data = std::make_shared<const std::string>(o.text);
            } else {
                const auto it = t->pictures.find(o.picture);
                if (it == t->pictures.end()) continue;
                spec.type = it->second.type;
                spec.file = it->second.file;
            }
            auto& asked = m.pictures[{s.key, s.w, s.h}];
            asked.version = version;
            asked.coming = true;
            m.pictures_wanted.emplace_back(std::move(spec), s.w, s.h);
        }
    }
    std::vector<Cmd> cmds;
    for (WebFace& f : web_faces_wanted()) {
        cmds.push_back(Cmd{mayag::LoadFont<Msg>{f.role, std::move(f.family), true, [](std::string) -> Msg { return FontIn{}; }}});
        cmds.push_back(Cmd{mayag::LoadFont<Msg>{f.role, std::move(f.fallbacks), true, [](std::string) -> Msg { return FontIn{}; }, true}});
    }
    return Cmd::batch(std::move(cmds));
}

} // namespace eemacs::app
