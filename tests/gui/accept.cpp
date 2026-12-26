// eemacs-gui-accept — the acceptance harness (elisp/acceptance.hpp) on the
// window frontend: the real program and engine on mayag's headless window.
//
//   eemacs-gui-accept OUT_DIR beginner|emacs contract|scenarios|crawl|commands|all

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

#include "editor/start.hpp"

#include <eemacs/elisp/acceptance.hpp>

namespace {

namespace accept = eemacs::elisp::acceptance;
using namespace eemacs::app;
using accept::Button;
using accept::Spot;

template <class A> struct GuiHost final : accept::Host {
    A& app;
    eemacs::elisp::Engine& e;
    const bool easy;
    std::vector<std::pair<eemacs::core::Setting, int>> settings;
    std::vector<bool> tree_open;   // the project panel's folders at the start
    GuiHost(A& a, eemacs::elisp::Engine& en) : app(a), e(en), easy(beginner(a.model())) {
        settle();
        tree_open = app.model().tree_open;
        for (const auto s : eemacs::core::offered_settings(eemacs::core::Frontend::gui))
            if (s != eemacs::core::Setting::emacs_mode) settings.emplace_back(s, current_setting(app.model(), s));
    }
    void restore() override {
        auto& m = const_cast<Model&>(app.model());   // a test's reset, not something a user does
        if (beginner(m) != easy) set_profile(m, easy ? Profile::beginner : Profile::emacs);
        m.overlay = overlay::None{};
        m.open_menu.reset();
        m.menu_sel.reset();
        m.tree_filter.reset();
        m.settings_tab = 0;
        if (m.panel != "files") m.panel = "files", eemacs::app::g_engine->post("(eemacs-panel-set 'files)");
        m.sidebar = true;
        if (m.tree_open.size() == tree_open.size()) m.tree_open = tree_open;
        else std::ranges::fill(m.tree_open, true);   // files came or went
        for (const auto& [s, v] : settings)
            if (current_setting(m, s) != v) change_setting(m, s, v);
    }

    static mayag::MouseButton button(Button b) {
        return b == Button::right ? mayag::MouseButton::right : b == Button::middle ? mayag::MouseButton::middle
                                                                                   : mayag::MouseButton::left;
    }
    static mayag::Vec2 at(const Spot& s) { return {s.x, s.y}; }

    void settle() override {
        for (int round = 0; round < 2; ++round) {   // drawing can tell Lisp a new size: once more
            app.tick();
            stalled |= !e.wait_idle(5.0);
            app.send(EngineFrame{});
            await_reads(app);
            // until nothing moves ("request" can be a tooltip's delay: not motion)
            const auto moving = [&] { const std::string_view w = app.host().frame_reason(); return !w.empty() && w != "request"; };
            app.window().drive_frames(true);
            for (int i = 0; i < 2 || (i < 40 && moving()); ++i) app.tick();
            app.window().drive_frames(false);
        }
    }
    std::string restless() override {
        app.window().move_to({app.model().size.x - 1, app.model().size.y - 1});
        app.window().drive_frames(true);   // each tick is 1/60 s, however fast the machine
        app.window().set_raster(false);
        for (int i = 0; i < 180; ++i) app.tick();   // three seconds, untouched
        app.window().set_raster(true);
        app.window().drive_frames(false);
        return app.host().frame_reason();
    }
    /// The control a press at `p` goes to, by the window's own rules.
    std::uint64_t reached(mayag::Vec2 p) {
        const mayag::Overlay* top = app.host().overlay_list().hit(p);
        return mayag::Interaction::identify_control(top ? top->content : app.tree(), p);
    }
    std::vector<Spot> spots() override {
        std::map<std::uint64_t, mayag::Rect> found;
        const auto walk = [&](const auto& self, const mayag::Node& n) -> void {
            if (n.style().id != 0 && eemacs::gui::decode(n.style().id))
                if (const auto r = app.node_rect(n.style().id); r && r->size.x > 0 && r->size.y > 0)
                    found.insert_or_assign(n.style().id, *r);
            for (const auto& k : n.children()) self(self, k);
        };
        walk(walk, app.tree());
        for (const auto& o : app.host().overlay_list().items()) walk(walk, o.content);
        // each at its middle, or the first point of a grid over it that isn't covered or scrolled away
        std::vector<Spot> out;
        for (const auto& [id, r] : found) {
            constexpr float at[] = {0.5f, 0.1f, 0.3f, 0.7f, 0.9f};
            bool done = false;
            for (const float fy : at)
                for (const float fx : at) {
                    const mayag::Vec2 p{r.origin.x + r.size.x * fx, r.origin.y + r.size.y * fy};
                    if (done || p.x < 0 || p.y < 0 || p.x >= app.model().size.x || p.y >= app.model().size.y) continue;
                    if (reached(p) != id) continue;
                    out.push_back(accept::spot_of(*eemacs::gui::decode(id), p.x, p.y));
                    done = true;
                }
        }
        return out;
    }
    std::optional<Spot> cell(int window, int line, int col) override {
        const auto& m = app.model();
        const auto* w = eemacs::gui::find_window(m.tree, eemacs::gui::WindowId{static_cast<std::uint16_t>(window)});
        const auto it = m.text_rects.find(static_cast<std::uint16_t>(window));
        if (!w || it == m.text_rects.end() || !it->second.ready()) return std::nullopt;
        const auto o = it->second.position.target();
        return Spot{"text", {window, line, col},
                    o.x + eemacs::gui::TextArea::place(w->vp, m.look, {line, col}).x + 0.2f * m.look.cell_w,
                    o.y + eemacs::gui::TextArea::place(w->vp, m.look, {line, col}).y + 0.5f * m.look.line_h};
    }
    void point(const Spot& s) override { app.window().move_to(at(s)); app.tick(); }
    void click(const Spot& s, Button b, int count) override {
        if (count == 1) {
            app.window().click(at(s), button(b), 1);
            app.tick();
            return;
        }
        // as Wayland sends them: no click count, and frames drawn in between
        app.window().set_tick_seconds(0.01);
        for (int i = 0; i < count; ++i) {
            app.window().click(at(s), button(b), 0);
            app.tick();
            stalled |= !e.wait_idle(5.0);
            app.send(EngineFrame{});
        }
        app.window().set_tick_seconds(0.5);
        app.tick();
    }
    int top(int window) override {
        const auto* w = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{static_cast<std::uint16_t>(window)});
        return w ? w->vp.pos.top : -1;
    }
    void drag(const Spot& a, const Spot& b) override {
        app.window().press(at(a));
        app.tick();
        for (int i = 1; i <= 4; ++i) {
            const float t = static_cast<float>(i) / 4.0f;
            app.window().move_to({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
            app.tick();
        }
        app.window().release(at(b));
        app.tick();
    }
    void wheel(const Spot& s, int down) override {
        app.window().move_to(at(s));
        for (int i = 0; i < down; ++i) {
            app.window().scroll(at(s), {0, -3.0f * app.model().look.line_h});
            app.tick();
        }
    }
    std::uint64_t picture() override {
        std::uint64_t h = 1469598103934665603ull;
        for (const auto b : app.window().framebuffer().to_rgba8()) h = (h ^ b) * 1099511628211ull;
        return h;
    }
    std::vector<std::string> audit() override {
        std::vector<std::string> out;
        const auto issues = mayag::layout::audit(app.tree());
        if (!issues.empty()) out.push_back(mayag::layout::format_issues(issues, 3));
        const auto& m = app.model();
        std::string drawn, lisp;
        eemacs::gui::for_each_window(m.tree, [&](const eemacs::gui::Window& w) { drawn += "[" + w.buffer.name + "]"; });
        for (const auto& w : m.snapshot->windows)
            if (const auto* b = m.snapshot->buffer(w.buffer)) {
                bool child = false;
                for (const auto& c : m.snapshot->child_frames) child |= c.window == w.id;
                if (!child) lisp += "[" + b->name + "]";
            }
        if (drawn != lisp) out.push_back("drawn " + drawn + ", Lisp has " + lisp);
        if (std::to_underlying(m.selected) != m.snapshot->selected) out.push_back("the wrong window looks selected");
        return out;
    }
    bool own_commands() const override { return true; }
    std::vector<std::string> words() override {
        std::vector<std::string> out;
        const mayag::Rect screen{{0, 0}, app.model().size};
        const auto walk = [&](const auto& self, const mayag::Node& n) -> void {
            const auto& f = n.frame();
            const bool seen = f.origin.x < screen.size.x && f.origin.y < screen.size.y && f.origin.x + f.size.x > 0 && f.origin.y + f.size.y > 0;
            if (seen && !n.text().empty()) out.emplace_back(n.text());
            if (seen && n.has_own_style()) {
                if (const auto& t = n.style().tooltip; !t.empty()) out.emplace_back(t);
                if (const auto& k = n.style().tooltip_keys; !k.empty()) out.emplace_back(k);
            }
            for (const auto& k : n.children()) self(self, k);
        };
        walk(walk, app.tree());
        for (const auto& o : app.host().overlay_list().items()) walk(walk, o.content);
        return out;
    }
    void shot(const std::string& path) override {
        const auto& fb = app.window().framebuffer();
        (void)mayag::imageio::write_png(path + ".png", fb.to_rgba8(), fb.width(), fb.height());
    }
};

} // namespace

int main(int argc, char** argv) {
    eemacs::elisp::LispScope lisp;
    if (const auto rc = run_batch(argc, argv)) return *rc;   // the package installer's child
    const auto out = std::filesystem::absolute(argc > 1 ? argv[1] : "accept");
    const bool beginner = argc <= 2 || std::string_view(argv[2]) != "emacs";
    const std::string part = argc > 3 ? argv[3] : "all";
    std::filesystem::remove_all(out);
    accept::sample_project(out);
    (beginner ? g_start_beginner : g_start_emacs) = true;
    g_first_run = false;
    g_config_path = (out / "config").string();
    if (!start_backend({(out / "project").string()})) {
        std::printf("skipped: no Emacs Lisp for elispp\n");
        return accept::kSkipped;
    }
    mayag::AppConfig cfg;
    cfg.size = {1440, 900};
    cfg.fonts = fonts();
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    return mayag::run_headless<App>(std::move(cfg), [&](auto& app) {
        auto& e = eemacs::elisp::engine();
        GuiHost host(app, e);
        return accept::run(e, host, beginner, out, part, EEMACS_LISP_DIR);
    });
}
