// eemacs-gui-tests — the GUI's logic and its pixels, with no window.
//
// Drives the REAL program headlessly (software rasteriser): sends real
// messages and gestures, then asserts on the model, the laid-out tree (node
// rects, accessibility, layout audit) and the framebuffer's actual pixels —
// so "the cursor is drawn in the theme's cursor face" is checked, not assumed.

#include <cmath>
#include <cstdio>
#include <string>

#include "demo/program.hpp"

namespace {

using namespace demo;
namespace t_ = eemacs::gui::target;
using eemacs::gui::encode;

int g_failed = 0, g_passed = 0;

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (cond) ++g_passed;                                                               \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

[[nodiscard]] bool near(mayag::Color<mayag::Srgb> a, eemacs::gui::Rgb b, float tol = 0.06f) {
    return std::abs(a.c0 - b.c0) < tol && std::abs(a.c1 - b.c1) < tol && std::abs(a.c2 - b.c2) < tol;
}

mayag::KeyEvent key(mayag::Key k, bool ctrl = false, bool alt = false) {
    mayag::KeyEvent e;
    e.key = k;
    e.mods.ctrl = ctrl;
    e.mods.alt = alt;
    return e;
}

template <class F>
void with_app(F&& f, mayag::Vec2 size = {1280, 800}) {
    mayag::AppConfig cfg;
    cfg.size = size;
    cfg.fonts = demo::fonts();
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    (void)mayag::run_headless<demo::App>(std::move(cfg), [&](auto& app) {
        for (int i = 0; i < 3; ++i) app.tick();
        f(app);
        return 0;
    });
}

void test_target_codec() {
    std::printf("target: node id isomorphism\n");
    const eemacs::gui::Target a = t_::ModeLineSeg{eemacs::gui::WindowId{7}, eemacs::gui::ModeSeg::vc};
    const auto back = eemacs::gui::decode(encode(a));
    CHECK(back && eemacs::gui::same(*back, a));
    CHECK(!eemacs::gui::same(t_::Tab{1}, t_::TabClose{1}));
    CHECK(!eemacs::gui::decode(mayag::dsl::node_id("save")).has_value() ||
          eemacs::gui::decode(mayag::dsl::node_id("save"))->index() < std::variant_size_v<eemacs::gui::Target>);
}

void test_themes() {
    std::printf("themes: total and legible\n");
    for (const auto* t : eemacs::gui::themes::all()) {
        const auto issues = eemacs::gui::audit_contrast(*t);
        for (const auto& i : issues)
            std::printf("    %s: %s %.2f < %.1f\n", std::string(t->name).c_str(), std::string(i.face).c_str(), i.ratio, i.needed);
        CHECK(issues.empty());
    }
}

void test_tree_algebra() {
    std::printf("window tree: split / seam / nudge / delete\n");
    using namespace eemacs::gui;
    WindowNode root{Window{.id = WindowId{1}}};
    CHECK(split_window(root, WindowId{1}, Axis::row, Window{.id = WindowId{2}}, SplitId{1}));
    CHECK(split_window(root, WindowId{2}, Axis::column, Window{.id = WindowId{3}}, SplitId{2}));
    const auto s = seam_below(root, WindowId{2});
    CHECK(s && s->split == SplitId{2} && s->index == 0);
    CHECK(!seam_below(root, WindowId{3}));
    Split* sp = find_split(root, SplitId{1});
    nudge(*sp, 0, 100, 1000);
    CHECK(sp->weights[0] > sp->weights[1]);
    nudge(*sp, 0, 10000, 1000);
    CHECK(sp->weights[1] > 0);
    CHECK(delete_window(root, WindowId{3}) && delete_window(root, WindowId{2}));
    CHECK(std::holds_alternative<Window>(root.node));
}

void test_frame_renders() {
    std::printf("frame: clean layout, every region named, faces reach the pixels\n");
    with_app([](auto& app) {
        const auto issues = mayag::layout::audit(app.tree());
        if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 10).c_str());
        CHECK(issues.empty());

        const eemacs::gui::WindowId w1{1};
        const auto ta = app.node_rect(encode(t_::TextArea{w1}));
        const auto cur = app.node_rect(encode(t_::Cursor{w1}));
        const auto ml = app.node_rect(encode(t_::ModeLine{w1}));
        const auto div = app.node_rect(encode(t_::Divider{eemacs::gui::SplitId{1}, 0}));
        const auto menu = app.node_rect(encode(t_::MenuTitle{eemacs::gui::MenuId{0}}));
        const auto echo = app.node_rect(encode(t_::EchoArea{}));
        CHECK(ta && cur && ml && div && menu && echo);
        if (ta && div) CHECK(div->origin.x >= ta->origin.x + ta->size.x);
        if (ta && ml) CHECK(ml->origin.y >= ta->origin.y + ta->size.y - 1);
        if (echo) CHECK(std::abs(echo->origin.y + echo->size.y - 800) < 1.5f);

        const auto& th = eemacs::gui::themes::eemacs_mocha;
        if (cur) CHECK(near(app.window().pixel({cur->origin.x + 1, cur->origin.y + 2}), th.cursor));
        if (ta)  CHECK(near(app.window().pixel({ta->origin.x + ta->size.x - 30, ta->origin.y + ta->size.y - 4}), th.bg_window));
        if (echo) CHECK(near(app.window().pixel({echo->origin.x + 600, echo->origin.y + 10}), th.bg_bar));
        if (ml) CHECK(near(app.window().pixel({ml->origin.x + ml->size.x / 2, ml->origin.y + ml->size.y / 2}), th.bg_bar_active, 0.08f));
    });
}

void test_mouse() {
    std::printf("mouse: click point, double-click word, drag region, wheel, divider drag\n");
    with_app([](auto& app) {
        const eemacs::gui::WindowId w1{1};
        const auto ta = app.node_rect(encode(t_::TextArea{w1}));
        CHECK(ta.has_value());
        if (!ta) return;
        const auto& l = app.model().look;

        // click on line 3, column 4
        const mayag::Vec2 p{ta->origin.x + eemacs::gui::TextArea::kTextX + 4.4f * l.cell_w, ta->origin.y + 3.5f * l.line_h};
        app.window().click(p);
        app.tick();
        const auto* w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.point.line == 3 && w->vp.point.col == 4);

        // double-click selects the word under the pointer
        app.window().double_click({ta->origin.x + eemacs::gui::TextArea::kTextX + 2.5f * l.cell_w, ta->origin.y + 2.5f * l.line_h});
        app.tick();
        w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.mark.has_value() && w->vp.mark->line == 2 && w->vp.point.line == 2 && w->vp.point.col > w->vp.mark->col);

        // drag extends a region across lines
        app.window().press({ta->origin.x + 30, ta->origin.y + 5.5f * l.line_h});
        app.tick();
        app.window().move_to({ta->origin.x + 200, ta->origin.y + 9.5f * l.line_h});
        app.tick();
        app.window().release({ta->origin.x + 200, ta->origin.y + 9.5f * l.line_h});
        app.tick();
        w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.mark && w->vp.mark->line == 5 && w->vp.point.line == 9);

        // wheel scrolls that window, pixel-precise
        const float before = w ? w->vp.scroll->offset.y : 0;
        app.window().push(mayag::ScrollEvent{.delta = {0, -60}, .position = {ta->origin.x + 100, ta->origin.y + 100}});
        app.tick();
        w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.scroll->offset.y > before);

        // drag the divider: the left window gets wider
        const auto div = app.node_rect(encode(t_::Divider{eemacs::gui::SplitId{1}, 0}));
        CHECK(div.has_value());
        if (div) {
            const auto c = div->center();
            app.window().press(c);
            app.tick();
            app.window().move_to({c.x + 60, c.y});
            app.tick();
            app.window().release({c.x + 60, c.y});
            app.tick(); app.tick();
            const auto ta2 = app.node_rect(encode(t_::TextArea{w1}));
            CHECK(ta2 && ta2->size.x > ta->size.x + 40);
        }
    });
}

void test_chrome_clicks() {
    std::printf("chrome: menus, which-key, M-x, theme switch, popups at point\n");
    with_app([](auto& app) {
        // menu title opens its dropdown, an item runs its command
        app.click(encode(t_::MenuTitle{eemacs::gui::MenuId{2}}));
        CHECK(app.model().open_menu == eemacs::gui::MenuId{2});
        CHECK(app.node_rect(encode(t_::MenuItem{eemacs::gui::MenuId{2}, 1})).has_value());
        const bool hl = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line;
        app.click(encode(t_::MenuItem{eemacs::gui::MenuId{2}, 2}));   // "Highlight Current Line"
        CHECK(!app.model().open_menu.has_value());
        CHECK(eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line != hl);

        // C-x shows which-key; clicking "split-window-right" splits
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.tick();
        CHECK(std::holds_alternative<overlay::WhichKey>(app.model().overlay));
        const auto entry = app.node_rect(encode(t_::WhichKeyEntry{3}));
        CHECK(entry.has_value());
        if (entry) {
            app.click(encode(t_::WhichKeyEntry{3}));
            int windows = 0;
            eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++windows; });
            CHECK(windows == 4);
        }

        // M-x, type, Enter: orderless filters, the command runs
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"theme next"});
        app.tick();
        CHECK(app.model().minibuffer && demo::candidates(app.model()).size() == 1);
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.tick(); app.tick();
        CHECK(app.model().theme == 1);
        const auto ta = app.node_rect(encode(t_::TextArea{app.model().selected}));
        if (ta) CHECK(near(app.window().pixel({ta->origin.x + ta->size.x - 30, ta->origin.y + ta->size.y - 4}),
                           eemacs::gui::themes::modus_vivendi.bg_window));

        // corfu anchors at the cursor
        app.send(KeyMsg{key(mayag::Key::slash, false, true)});
        app.tick(); app.tick();
        const auto cur = app.node_rect(encode(t_::Cursor{app.model().selected}));
        const auto item = app.node_rect(encode(t_::PopupItem{0}));
        CHECK(cur && item);
        if (cur && item) {
            const bool below = item->origin.y >= cur->origin.y + cur->size.y - 1;
            const bool above = item->origin.y < cur->origin.y;   // flipped: no room under the cursor
            CHECK(std::abs(item->origin.x - cur->origin.x) < 40 && (below || above));
        }
        app.click(encode(t_::PopupItem{2}));
        CHECK(std::holds_alternative<overlay::None>(app.model().overlay));
    });
}

void test_narrow() {
    std::printf("narrow frame: chrome degrades without overflow\n");
    with_app([](auto& app) {
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.send(KeyMsg{key(mayag::Key::n3)});
        for (int i = 0; i < 3; ++i) app.tick();
        const auto issues = mayag::layout::audit(app.tree());
        if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 10).c_str());
        CHECK(issues.empty());
    }, {900, 600});
}

} // namespace

int main() {
    test_target_codec();
    test_themes();
    test_tree_algebra();
    test_frame_renders();
    test_mouse();
    test_chrome_clicks();
    test_narrow();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
