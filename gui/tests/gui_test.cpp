// eemacs-gui-tests — the GUI's logic and its pixels, with no window.
//
// Drives the REAL program headlessly (software rasteriser): sends real
// messages and gestures, then asserts on the model, the laid-out tree (node
// rects, accessibility, layout audit) and the framebuffer's actual pixels —
// so "the cursor is drawn in the theme's cursor face" is checked, not assumed.

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "editor/program.hpp"

namespace {

using namespace eemacs::app;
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
    cfg.fonts = eemacs::app::fonts();
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    (void)mayag::run_headless<eemacs::app::App>(std::move(cfg), [&](auto& app) {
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

void test_lisp_faces() {
    std::printf("themes: the frame's faces come from Lisp's, and stay legible\n");
    using eemacs::core::FaceColor;
    using eemacs::core::FaceSet;
    namespace th = eemacs::gui::themes;
    const auto& fallback = th::eemacs_mocha;
    // stock Emacs faces: the house look
    CHECK(th::from_faces(FaceSet{.stock = true}, fallback).name == fallback.name);
    // a house theme, loaded as a deftheme: exactly its native palette
    {
        const auto lisp = th::theme_lisp(th::nord);
        CHECK(lisp.find("(deftheme nord") != std::string::npos && lisp.find("(provide-theme 'nord)") != std::string::npos);
        CHECK(lisp.find("'(default ((t (:foreground \"#") != std::string::npos);
        auto hex = [](eemacs::gui::Rgb c) {
            auto ch = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
            return ch(c.c0) << 16 | ch(c.c1) << 8 | ch(c.c2);
        };
        FaceSet fs{.theme = "nord", .faces = {FaceColor{"default", hex(th::nord.fg_default), hex(th::nord.bg_window), true, true}}};
        CHECK(th::house_for(fs) == &th::nord);
        // ... until init.el changes its default face: then derived from the faces
        fs.faces[0].bg = 0x101010;
        CHECK(th::house_for(fs) == nullptr);
        CHECK(th::from_faces(fs, fallback).bg_window.c0 < 0.07f);
    }
    // a package theme (or set-face-attribute) with clashing leftovers: a dark
    // default over a light theme's mode line, region and keyword colours
    FaceSet mixed{.theme = "modus-operandi",
                  .faces = {FaceColor{"default", 0xe0e0e0, 0x20242c, true, true},
                            FaceColor{"mode-line", 0x000000, 0xc8c8c8, true, true},
                            FaceColor{"mode-line-inactive", 0x585858, 0xe6e6e6, true, true},
                            FaceColor{"region", 0, 0xbdbdbd, false, true},
                            FaceColor{"font-lock-keyword-face", 0x531ab6, 0, true, false},
                            FaceColor{"font-lock-comment-face", 0x595959, 0, true, false}}};
    const auto t = th::from_faces(mixed, fallback);
    CHECK(t.name == "modus-operandi");
    CHECK(t.chrome.mode == mayag::Mode::dark);
    // Lisp's colours are drawn faithfully (a theme's own choices, even below
    // the house themes' AA), but nothing is left unreadable.
    auto floor_ok = [](const eemacs::gui::EmacsTheme& x) {
        using R = eemacs::gui::Rgb eemacs::gui::EmacsTheme::*;
        bool ok = true;
        for (R f : {&eemacs::gui::EmacsTheme::fg_default, &eemacs::gui::EmacsTheme::fl_keyword, &eemacs::gui::EmacsTheme::fl_string,
                    &eemacs::gui::EmacsTheme::fl_function, &eemacs::gui::EmacsTheme::fg_accent, &eemacs::gui::EmacsTheme::fg_error})
            ok &= mayag::contrast_ratio(x.*f, x.bg_window) >= 3.0f;
        ok &= mayag::contrast_ratio(x.fl_comment, x.bg_window) >= 2.0f;
        for (R b : {&eemacs::gui::EmacsTheme::region, &eemacs::gui::EmacsTheme::bg_bar, &eemacs::gui::EmacsTheme::bg_bar_active})
            ok &= mayag::contrast_ratio(x.fg_default, x.*b) >= 3.0f;
        ok &= mayag::contrast_ratio(x.fg_on_accent, x.fg_accent) >= 4.5f;
        return ok;
    };
    CHECK(floor_ok(t));
    CHECK(mayag::contrast_ratio(t.fg_default, t.bg_bar_active) >= 3.0f);   // the light mode line was not taken
    // a coherent package theme is taken as Lisp has it
    FaceSet coherent{.theme = "some-theme",
                     .faces = {FaceColor{"default", 0xdcdccc, 0x3f3f3f, true, true},
                               FaceColor{"region", 0, 0x2b2b2b, false, true},
                               FaceColor{"font-lock-string-face", 0xcc9393, 0, true, false}}};
    const auto z = th::from_faces(coherent, fallback);
    auto close = [](eemacs::gui::Rgb a, std::uint32_t h) { return std::abs(a.c0 - static_cast<float>(h >> 16) / 255.0f) < 0.01f; };
    CHECK(close(z.bg_window, 0x3f3f3f) && close(z.region, 0x2b2b2b) && close(z.fl_string, 0xcc9393));
    CHECK(floor_ok(z));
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

/// What an input may cost, counted rather than timed (timings drift with
/// the machine; counts don't): on a 100k-line file, a keystroke re-shades a
/// few tiles, a trackpad scroll replays nearly every row it already drew,
/// dragging a divider keeps the panes it doesn't touch, and a window resize
/// keeps tiles that didn't change. A regression to "redo everything" fails
/// here, whatever the hardware.
void test_work_budget() {
    std::printf("work budget: inputs redo only what they changed\n");
    with_app([](auto& app) {
        auto& m = const_cast<eemacs::app::Model&>(app.model());
        m.overlay = eemacs::app::overlay::None{};
        eemacs::app::Buffer* b = nullptr;
        for (auto& x : m.buffers)
            if (x.info.name == "text_area.cpp") b = &x;
        CHECK(b != nullptr);
        if (!b) return;
        std::string src;
        for (int i = 0; i < 100000; ++i)
            src += i % 3 ? "    const auto x = value * 2 + " + std::to_string(i % 97) + ";\n" : "int f_" + std::to_string(i) + "(int value) {\n";
        b->text = Text::make(src, Lang::cpp);
        eemacs::gui::Window* w = eemacs::gui::find_window(m.tree, eemacs::gui::WindowId{1});
        m.selected = w->id;
        eemacs::app::show(*w, *b);
        w->vp.point = {50000, 4};
        w->vp.pos.to(49990, b->text->line_count());
        for (int i = 0; i < 3; ++i) app.tick();

        auto& win = app.window();
        const auto shaded = [&](auto&& step, int frames) {
            const auto t0 = win.tiles_total(), r0 = win.tiles_reused();
            for (int i = 0; i < frames; ++i) step(i);
            const auto t = win.tiles_total() - t0, r = win.tiles_reused() - r0;
            return t ? static_cast<double>(t - r) / static_cast<double>(t) : 1.0;
        };
        const double typing = shaded([&](int) { app.send(eemacs::app::Typed{"x"}); app.tick(); }, 10);
        std::printf("    typing re-shades %.0f%% of tiles\n", typing * 100);
        CHECK(typing < 0.15);

        const auto ta = encode(t_::TextArea{w->id});
        const auto p0 = app.host().paint_cache_stats();
        const double scrolling = shaded([&](int) {
            app.send(eemacs::app::Wheel{mayag::Scrolled{.node = ta, .local = {400, 300}, .delta = {0, -3.7f}}});
        }, 30);
        const auto p1 = app.host().paint_cache_stats();
        const auto hits = p1.hits - p0.hits, misses = p1.misses - p0.misses;
        std::printf("    trackpad scroll: %llu rows replayed, %llu drawn\n", static_cast<unsigned long long>(hits),
                    static_cast<unsigned long long>(misses));
        CHECK(hits > 8 * misses);
        (void)scrolling;

        const auto div = encode(t_::Divider{eemacs::gui::SplitId{1}, 0});
        app.send(eemacs::app::Press{mayag::Pressed{.node = div, .local = {2, 300}}});
        const double dragging = shaded([&](int i) {
            app.send(eemacs::app::Drag{mayag::Dragged{.node = div, .local = {2, 300}, .travel = {mayag::Vec2{3.0f * static_cast<float>(i + 1), 0}}}});
        }, 20);
        std::printf("    divider drag re-shades %.0f%% of tiles\n", dragging * 100);
        CHECK(dragging < 0.7);

        const double resizing = shaded([&](int i) {
            win.resize({1280.0f - 4.0f * static_cast<float>(i + 1), 800.0f - 2.0f * static_cast<float>(i + 1)});
            app.tick();
        }, 10);
        std::printf("    window resize re-shades %.0f%% of tiles\n", resizing * 100);
        CHECK(resizing < 0.9);
        CHECK(win.damage_mismatches() == 0);
    });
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
        const auto pos = app.node_rect(encode(t_::ModeLineSeg{w1, eemacs::gui::ModeSeg::position}));
        const auto div = app.node_rect(encode(t_::Divider{eemacs::gui::SplitId{1}, 0}));
        const auto menu = app.node_rect(encode(t_::MenuTitle{eemacs::gui::MenuId{0}}));
        const auto echo = app.node_rect(encode(t_::EchoArea{}));
        // beginners: no mode line per pane; the selected pane's status sits in the bottom row
        CHECK(ta && cur && !ml && pos && div && menu && echo);
        if (ta && div) CHECK(div->origin.x >= ta->origin.x + ta->size.x);
        if (pos && echo) CHECK(pos->origin.y >= echo->origin.y && pos->origin.x > echo->origin.x + echo->size.x / 2);
        if (echo) CHECK(std::abs(echo->origin.y + echo->size.y - 800) < 1.5f);

        const auto& th = eemacs::gui::themes::eemacs_mocha;
        if (cur) CHECK(near(app.window().pixel({cur->origin.x + 1, cur->origin.y + 2}), th.cursor));
        if (ta)  CHECK(near(app.window().pixel({ta->origin.x + ta->size.x - 30, ta->origin.y + ta->size.y - 4}), th.bg_window));
        if (echo) CHECK(near(app.window().pixel({echo->origin.x + 400, echo->origin.y + 10}), th.bg_bar));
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
        // the view opens with point in sight (not necessarily at line 0): aim at lines through it
        const int top = eemacs::gui::find_window(app.model().tree, w1)->vp.pos.top;
        const auto row = [&](float k) { return ta->origin.y + (k - static_cast<float>(top)) * l.line_h; };

        // click on the view's 4th line, column 4
        const mayag::Vec2 p{ta->origin.x + eemacs::gui::TextArea::kTextX + 4.4f * l.cell_w, row(static_cast<float>(top) + 3.5f)};
        app.window().click(p);
        app.tick();
        const auto* w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.point.line == top + 3 && w->vp.point.col == 4);

        // double-click selects the word under the pointer
        app.window().double_click({ta->origin.x + eemacs::gui::TextArea::kTextX + 2.5f * l.cell_w, row(static_cast<float>(top) + 2.5f)});
        app.tick();
        w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.mark.has_value() && w->vp.mark->line == top + 2 && w->vp.point.line == top + 2 && w->vp.point.col > w->vp.mark->col);

        // drag extends a region across lines
        app.window().press({ta->origin.x + 30, row(static_cast<float>(top) + 5.5f)});
        app.tick();
        app.window().move_to({ta->origin.x + 200, row(static_cast<float>(top) + 9.5f)});
        app.tick();
        app.window().release({ta->origin.x + 200, row(static_cast<float>(top) + 9.5f)});
        app.tick();
        w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && w->vp.mark && w->vp.mark->line == top + 5 && w->vp.point.line == top + 9);

        // wheel scrolls that window, pixel-precise
        const auto before = w ? w->vp.pos : eemacs::core::LineScroll{};
        app.window().push(mayag::ScrollEvent{.delta = {0, -60}, .position = {ta->origin.x + 100, ta->origin.y + 100}});
        app.tick();
        w = eemacs::gui::find_window(app.model().tree, w1);
        CHECK(w && (w->vp.pos.top > before.top || (w->vp.pos.top == before.top && w->vp.pos.frac > before.frac)));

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
        CHECK(app.node_rect(encode(t_::MenuItem{eemacs::gui::MenuId{2}, 3})).has_value());
        const bool hl = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line;
        app.click(encode(t_::MenuItem{eemacs::gui::MenuId{2}, 4}));   // "Highlight Current Line" (after Project Panel, —, DISPLAY)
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
            CHECK(windows == 3);   // code | start page, split once more
        }

        // M-x, type, Enter: orderless filters, the command runs
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"theme next"});
        app.tick();
        CHECK(app.model().minibuffer && eemacs::app::candidates(app.model()).size() == 1);
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.tick(); app.tick();
        CHECK(app.model().theme == 1);
        // the theme reached the pixels: the pane's background, sampled where no text
        // is drawn (the right margin of a short line, past the scroll bar's gutter)
        const auto ta = app.node_rect(encode(t_::TextArea{app.model().selected}));
        const auto& vivendi = eemacs::gui::themes::modus_vivendi;
        if (ta) CHECK(near(app.window().pixel({ta->origin.x + ta->size.x - 30, ta->origin.y + 6}), vivendi.bg_window) ||
                      near(app.window().pixel({ta->origin.x + ta->size.x - 30, ta->origin.y + 6}), vivendi.hl_line));

        // corfu anchors at the cursor
        app.send(KeyMsg{key(mayag::Key::slash, false, true)});
        app.tick(); app.tick();
        const auto cur = app.node_rect(encode(t_::Cursor{app.model().selected}));
        const auto item = app.node_rect(encode(t_::PopupItem{0}));
        CHECK(cur && item);
        if (cur && item) {
            const bool below = item->origin.y >= cur->origin.y + cur->size.y - 1;
            const bool above = item->origin.y < cur->origin.y;   // flipped: no room under the cursor
            // under/over the cursor, left-aligned to it, or slid left to stay on screen
            const bool aligned = std::abs(item->origin.x - cur->origin.x) < 40 || item->origin.x < cur->origin.x;
            CHECK(aligned && (below || above));
        }
        app.click(encode(t_::PopupItem{2}));
        CHECK(std::holds_alternative<overlay::None>(app.model().overlay));
    });
}

void test_profiles() {
    std::printf("profiles: beginner names, Lisp search, \u2318 keys, Emacs mode\n");
    with_app([](auto& app) {
        // beginner by default: no Lisp on screen
        CHECK(app.model().profile == Profile::beginner);
        bool lisp_visible = false;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& w) {
            if (w.buffer.name == "init.el" || w.buffer.name == "*scratch*") lisp_visible = true;
        });
        CHECK(!lisp_visible);
        CHECK(eemacs::app::buffer_named(app.model(), "Welcome")->text->line_count() > 10);

        // the start page is a rendered page: its first card opens the palette,
        // which floats (no minibuffer in the echo area) and closes on its backdrop
        const auto card = app.node_rect(encode(t_::PageAction{eemacs::gui::WindowId{2}, 0}));
        CHECK(card.has_value());
        app.click(encode(t_::PageAction{eemacs::gui::WindowId{2}, 0}));
        CHECK(app.model().minibuffer.has_value());
        app.tick();
        CHECK(!app.node_rect(encode(t_::Minibuffer{})) ||
              app.node_rect(encode(t_::Minibuffer{}))->origin.y < 200);   // at the top, not the echo area
        app.window().press({20, 700});   // the dimmed area beside the panel
        app.tick();
        app.window().release({20, 700});
        app.tick();
        CHECK(!app.model().minibuffer.has_value());

        // the palette shows titles, yet the Lisp name and the summary still find them
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"split-window-right"});
        app.tick();
        auto c = eemacs::app::candidates(app.model());
        CHECK(c.size() == 1 && c[0].text == "Split Right" && c[0].group == std::string("PANES"));
        app.send(KeyMsg{key(mayag::Key::escape)});
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"side by side"});
        app.tick();
        c = eemacs::app::candidates(app.model());
        CHECK(!c.empty() && c[0].text == "Split Right");
        app.send(KeyMsg{key(mayag::Key::escape)});

        // Quick Open: fuzzy over the whole project, best match first; Enter opens it
        const_cast<Model&>(app.model()).selected = eemacs::gui::WindowId{1};
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::quick_open);
        app.send(Typed{"tac"});
        app.tick();
        c = eemacs::app::candidates(app.model());
        CHECK(!c.empty() && c[0].text == "text_area.cpp" && c[0].annotation == "gui/src/text_area");
        app.send(KeyMsg{key(mayag::Key::escape)});
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::quick_open);
        app.send(Typed{"readme"});
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.tick();
        CHECK(eemacs::gui::find_window(app.model().tree, app.model().selected)->buffer.name == "README.md");
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::quick_open);
        app.send(Typed{"zzzq"});
        app.tick();
        CHECK(eemacs::app::candidates(app.model()).empty());
        app.send(KeyMsg{key(mayag::Key::escape)});
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::quick_open);   // back to the code
        app.send(Typed{"text_area"});
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.tick();

        // Settings: the start page card opens it; a switch flips every code pane;
        // a segmented choice picks; a theme tile switches the theme
        app.click(encode(t_::PageAction{eemacs::gui::WindowId{2}, 4}));
        CHECK(eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{2})->buffer.name == "Settings");
        app.tick();
        // it opens on Appearance; the Editor tab shows the editor's rows (and not Appearance's)
        const auto idx = [](eemacs::core::Setting s) { return static_cast<std::uint8_t>(eemacs::app::setting_index(s)); };
        CHECK(app.node_rect(encode(t_::PageTab{eemacs::gui::WindowId{2}, 1})).has_value());
        CHECK(app.node_rect(encode(t_::PageSetting{eemacs::gui::WindowId{2}, 0, 0})).has_value());   // a theme tile
        app.click(encode(t_::PageTab{eemacs::gui::WindowId{2}, 1}));
        app.tick();
        CHECK(app.model().settings_tab == 1);
        CHECK(!app.node_rect(encode(t_::PageSetting{eemacs::gui::WindowId{2}, 0, 0})).has_value());
        CHECK(app.node_rect(encode(t_::PageSetting{eemacs::gui::WindowId{2}, idx(eemacs::core::Setting::hl_line), 0})).has_value());
        CHECK(mayag::layout::audit(app.tree()).empty());
        const bool hl0 = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line;
        // (below the fold at 1280x800: deliver the click the host would send)
        app.send(Click{mayag::Clicked{.node = encode(t_::PageSetting{eemacs::gui::WindowId{2}, idx(eemacs::core::Setting::hl_line), 0})}});
        app.tick();
        CHECK(eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line != hl0);
        app.send(Click{mayag::Clicked{.node = encode(t_::PageSetting{eemacs::gui::WindowId{2}, idx(eemacs::core::Setting::line_numbers), 1})}});   // Line numbers: Absolute
        app.tick();
        CHECK(eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.numbers ==
              eemacs::gui::LineNumbers::absolute);
        app.click(encode(t_::PageTab{eemacs::gui::WindowId{2}, 0}));   // back to Appearance
        app.tick();
        app.click(encode(t_::PageSetting{eemacs::gui::WindowId{2}, 0, 2}));   // Theme #3
        CHECK(app.model().theme == 2);
        app.click(encode(t_::PageSetting{eemacs::gui::WindowId{2}, 0, 0}));
        const_cast<Model&>(app.model()).selected = eemacs::gui::WindowId{2};
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::welcome);   // back to the start page
        const_cast<Model&>(app.model()).selected = eemacs::gui::WindowId{1};
        app.tick();

        // Choose Your Setup: a modal; arrows move, Enter picks, clicks pick
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::choose_setup);
        app.tick();
        CHECK(std::holds_alternative<overlay::Onboarding>(app.model().overlay));
        CHECK(app.node_rect(encode(t_::ChooserOption{1})).has_value());
        app.send(KeyMsg{key(mayag::Key::right)});
        CHECK(std::get<overlay::Onboarding>(app.model().overlay).selected == 1);
        app.send(KeyMsg{key(mayag::Key::left)});
        app.send(KeyMsg{key(mayag::Key::enter)});
        CHECK(std::holds_alternative<overlay::None>(app.model().overlay));
        CHECK(app.model().profile == Profile::beginner);

        // project panel: visible for beginners; a folder row collapses; a file opens in the selected pane
        CHECK(app.model().sidebar);
        CHECK(app.node_rect(encode(t_::SidebarRow{0})).has_value());
        const auto rows_before = eemacs::app::visible_tree(app.model()).size();
        app.click(encode(t_::SidebarRow{0}));   // "core" (closed) opens
        CHECK(eemacs::app::visible_tree(app.model()).size() > rows_before);
        app.click(encode(t_::SidebarRow{0}));
        CHECK(eemacs::app::visible_tree(app.model()).size() == rows_before);
        {
            const auto rows = eemacs::app::visible_tree(app.model());
            for (std::size_t r = 0; r < rows.size(); ++r)
                if (eemacs::app::project_tree()[static_cast<std::size_t>(rows[r])].name == "README.md") {
                    app.send(Click{mayag::Clicked{.node = encode(t_::SidebarRow{static_cast<std::uint16_t>(r)})}});
                    app.tick();
                }
        }
        CHECK(eemacs::gui::find_window(app.model().tree, app.model().selected)->buffer.name == "README.md");
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::toggle_sidebar);
        CHECK(!app.model().sidebar);
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::toggle_sidebar);

        // right-click a folder: its menu (header = the folder) opens and the row is marked;
        // Collapse All closes every folder; Copy Path on a file says the path
        app.send(Press{mayag::Pressed{.node = encode(t_::SidebarRow{1}), .local = {40, 10},
                                      .button = mayag::MouseButton::right}});
        app.tick();
        CHECK(std::holds_alternative<overlay::TreeMenu>(app.model().overlay));
        {
            const auto entries = eemacs::app::tree_menu_entries(app.model(), 1);
            const auto* hd = entries.empty() ? nullptr : std::get_if<eemacs::gui::menu::Header>(&entries[0]);
            CHECK(hd && hd->label == "gui");
            CHECK(eemacs::app::sidebar_of(app.model()).rows[1].marked);
            int collapse_all = -1;
            for (std::size_t k = 0; k < entries.size(); ++k)
                if (const auto* it = std::get_if<eemacs::gui::menu::Item>(&entries[k]); it && it->label == "Collapse All")
                    collapse_all = static_cast<int>(k);
            CHECK(collapse_all >= 0);
            app.click(encode(t_::MenuItem{eemacs::gui::kTreeMenu, static_cast<std::uint8_t>(collapse_all)}));
            CHECK(std::holds_alternative<overlay::None>(app.model().overlay));
            for (const int i : eemacs::app::visible_tree(app.model())) CHECK(eemacs::app::project_tree()[static_cast<std::size_t>(i)].depth == 0);
        }
        {
            const auto rows = eemacs::app::visible_tree(app.model());
            int readme = -1;
            for (std::size_t r = 0; r < rows.size(); ++r)
                if (eemacs::app::project_tree()[static_cast<std::size_t>(rows[r])].name == "README.md") readme = static_cast<int>(r);
            // a real right-click and a real click, so the Cmd runs: the path is on the clipboard
            app.send(Press{mayag::Pressed{.node = encode(t_::SidebarRow{static_cast<std::uint16_t>(readme)}),
                                          .local = {40, 10}, .button = mayag::MouseButton::right}});
            app.tick();
            app.click(encode(t_::MenuItem{eemacs::gui::kTreeMenu, 4}));   // Copy Path
            const auto* msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
            CHECK(msg && msg->text.ends_with("/README.md"));
            CHECK(app.window().get_clipboard() == "~/projects/eemacs/README.md");
        }
        {
            // Copy puts the region's text on the clipboard
            Model& mm = const_cast<Model&>(app.model());
            mm.selected = eemacs::gui::WindowId{1};
            eemacs::gui::Window* w = eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1});
            const std::string first(w->vp.text->line(0).substr(0, 6));
            w->vp.mark = eemacs::gui::Pos{0, 0};
            w->vp.point = eemacs::gui::Pos{0, 6};
            app.send(KeyMsg{key(mayag::Key::w, false, true)});   // M-w
            CHECK(app.window().get_clipboard() == first);
        }
        for (std::size_t k = 0; k < eemacs::app::project_tree().size(); ++k)   // restore the default folders
            const_cast<Model&>(app.model()).tree_open[k] = eemacs::app::project_tree()[k].open;

        // key notation: Emacs keys in platform style, ⌘ where the Mac has one
        CHECK(eemacs::app::pretty_keys("C-x C-f", KeyStyle::mac) == "\u2303X \u2303F");
        CHECK(eemacs::app::pretty_keys("C-x C-f", KeyStyle::pc) == "Ctrl+X, Ctrl+F");
        CHECK(eemacs::app::pretty_keys("M-w", KeyStyle::emacs) == "M-w");

        // ⌘\ splits right on a Mac keyboard; Ctrl+\ is left to Emacs
        Model& mm = const_cast<Model&>(app.model());
        mm.keymap = mayag::Keymap::mac;
        CHECK(eemacs::app::keys_for(mm, Command::save_buffer) == "\u2318S");
        int before = 0, after = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++before; });
        mayag::KeyEvent cmd_bs;
        cmd_bs.key = mayag::Key::backslash;
        cmd_bs.mods = mayag::Mods{.super = true, .keymap = mayag::Keymap::mac};
        app.send(KeyMsg{cmd_bs});
        app.tick();
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++after; });
        CHECK(after == before + 1);

        // Help › Emacs Mode: Lisp names and Emacs notation come back
        app.click(encode(t_::MenuTitle{eemacs::gui::MenuId{5}}));
        app.click(encode(t_::MenuItem{eemacs::gui::MenuId{5}, 3}));
        CHECK(app.model().profile == Profile::emacs);
        CHECK(eemacs::app::keys_for(app.model(), Command::save_buffer) == "C-x C-s");
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"split-window-right"});
        app.tick();
        c = eemacs::app::candidates(app.model());
        CHECK(c.size() == 1 && c[0].text == "split-window-right");
        app.send(KeyMsg{key(mayag::Key::escape)});
        bool init_visible = false;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& w) {
            if (w.buffer.name == "init.el") init_visible = true;
        });
        CHECK(init_visible);
        // Emacs Mode: a mode line per pane again, the active one lit; no frame status
        app.tick(); app.tick();
        {
            const auto ml = app.node_rect(encode(t_::ModeLine{app.model().selected}));
            CHECK(ml.has_value());
            if (ml) CHECK(near(app.window().pixel({ml->origin.x + ml->size.x - 3, ml->origin.y + ml->size.y / 2}),
                               eemacs::app::current_theme(app.model()).bg_bar_active, 0.08f));
        }
        // ⌘ accelerators are a beginner nicety only
        mayag::KeyEvent cmd_s;
        cmd_s.key = mayag::Key::s;
        cmd_s.mods = mayag::Mods{.super = true, .keymap = mayag::Keymap::mac};
        CHECK(!eemacs::app::accelerator(app.model(), cmd_s));
    });
}

void test_hover() {
    std::printf("hover: rest on a word \u2192 its doc or its problem, after a delay\n");
    with_app([](auto& app) {
        const eemacs::gui::WindowId w1{1};
        const auto ta = app.node_rect(encode(t_::TextArea{w1}));
        CHECK(ta.has_value());
        if (!ta) return;
        const auto& l = app.model().look;
        if (auto* cw = eemacs::gui::find_window(const_cast<Model&>(app.model()).tree, w1)) cw->vp.pos = {};   // aim from line 0
        app.tick();
        const auto at = [&](int line, int col) {
            return mayag::Vec2{ta->origin.x + eemacs::gui::TextArea::kTextX + (static_cast<float>(col) + 1.5f) * l.cell_w,
                               ta->origin.y + (static_cast<float>(line) + 0.5f) * l.line_h};
        };
        // "first" (line 20): a doc card, but only once the delay runs out
        app.send(Moved{at(19, 14)});
        CHECK(app.model().hover_pending.has_value() && !app.model().hover.has_value());
        app.send(HoverFire{app.model().hover_seq});
        app.tick();
        CHECK(app.model().hover.has_value());
        {
            const auto card = eemacs::app::hover_card(app.model(), *app.model().hover);
            CHECK(card && card->kind == eemacs::gui::Tooltip::Kind::doc && card->title &&
                  card->title->find("first") != std::string::npos);
        }
        // a stale timer (the pointer moved on) does nothing
        app.send(Moved{at(19, 49)});   // "offset": shadows a member → a warning card
        app.send(HoverFire{app.model().hover_seq - 1});
        CHECK(!app.model().hover.has_value());
        app.send(HoverFire{app.model().hover_seq});
        app.tick();
        CHECK(app.model().hover.has_value());
        {
            const auto card = eemacs::app::hover_card(app.model(), *app.model().hover);
            CHECK(card && card->kind == eemacs::gui::Tooltip::Kind::warning && card->title &&
                  card->title->find("offset") != std::string::npos);
        }
        // a key dismisses it; empty space past the end of a line shows nothing
        app.send(KeyMsg{key(mayag::Key::down)});
        CHECK(!app.model().hover.has_value());
        app.send(Moved{at(1, 80)});
        CHECK(!app.model().hover_pending.has_value());
    });
}

void test_persist() {
    std::printf("custom.el: a change is saved as Customize writes it; the next launch restores it; init.el wins\n");
    const auto dir = std::filesystem::temp_directory_path() / "eemacs-gui-test";
    std::filesystem::remove_all(dir);
    eemacs::app::g_config_path = dir.string();
    eemacs::app::g_first_run = true;
    with_app([](auto& app) {
        CHECK(std::holds_alternative<overlay::Onboarding>(app.model().overlay));   // nothing saved: ask
        app.send(KeyMsg{key(mayag::Key::right)});
        app.send(KeyMsg{key(mayag::Key::enter)});                              // "I know Emacs"
        CHECK(app.model().profile == Profile::emacs);
        Model& mm = const_cast<Model&>(app.model());
        eemacs::app::change_setting(mm, eemacs::core::Setting::line_numbers, 1);   // Line numbers: Absolute
        // the code pane's cursor and scroll position: remembered with the layout
        if (auto* cw = eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1})) {
            cw->vp.point = {30, 4};
            cw->vp.pos.to(12, cw->vp.text->line_count());
            cw->tabs = std::vector<eemacs::gui::TabLine::Tab>{{"README.md", false}, {"text_area.cpp", true}};
            mm.selected = cw->id;
        }
        const float saved_line_h = mm.look.line_h;
        (void)eemacs::app::run(mm, Command::new_tab);   // a second tab, renamed: remembered next launch
        mm.tabs.rename("notes \"draft\"");
        (void)eemacs::app::run(mm, Command::split_right);   // its own layout: two panes side by side
        (void)eemacs::app::run(mm, Command::split_below);   // and the right one split (three panes)
        (void)eemacs::app::run(mm, Command::prev_tab);  // the first tab current
        const auto saved_count = mm.tabs.names.size();
        CHECK(!mm.tab_layouts.empty());
        eemacs::app::persist_settings(mm);
        CHECK(saved_count >= 2);
        CHECK(saved_line_h > 0);
    });
    std::string text;
    {
        std::ifstream in(dir / "custom.el");
        std::stringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }
    CHECK(text.find("(custom-set-variables") != std::string::npos);
    CHECK(text.find("'(eemacs-profile 'emacs)") != std::string::npos);
    CHECK(text.find("'(display-line-numbers-type t)") != std::string::npos);
    CHECK(text.find("'(eemacs-gui-theme 'eemacs-mocha)") != std::string::npos);
    CHECK(text.find("eemacs-gui-tabs") != std::string::npos && text.find("\\\"draft\\\"") != std::string::npos);
    CHECK(text.find("eemacs-gui-tab-layouts") != std::string::npos && text.find("(row (") != std::string::npos);
    CHECK(text.find(":point (30 4)") != std::string::npos && text.find(":top 12") != std::string::npos);
    CHECK(text.find(":tabs (\"README.md\" \"text_area.cpp\")") != std::string::npos);

    // the user's init.el turns the current-line highlight off: it wins, and the page locks it
    { std::ofstream(dir / "init.el") << ";;; init.el\n\n(global-hl-line-mode -1)\n"; }
    with_app([&](auto& app) {
        CHECK(!std::holds_alternative<overlay::Onboarding>(app.model().overlay));  // answered last time
        CHECK(app.model().profile == Profile::emacs);
        // the tabs came back: the renamed one is there, the first one current, one window layout
        bool notes = false;
        for (const auto& n : app.model().tabs.names) notes = notes || n == "notes \"draft\"";
        CHECK(notes && app.model().tabs.names.size() >= 2);
        CHECK(app.model().tabs.names[static_cast<std::size_t>(app.model().tabs.current)] != "notes \"draft\"");
        CHECK(app.model().shown_tab == app.model().tabs.current_id());
        CHECK(app.model().tabs.ids.size() == app.model().tabs.names.size());
        // the code pane came back where it was: the cursor on line 31, scrolled to line 13
        {
            const eemacs::gui::Window* cw = nullptr;
            eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) {
                if (!cw && x.buffer.name == "text_area.cpp") cw = &x;
            });
            CHECK(cw && cw->vp.point.line == 30 && cw->vp.point.col == 4);
            CHECK(cw && cw->tabs && cw->tabs->size() == 2 && (*cw->tabs)[0].name == "README.md" && cw->current_tab == 1);
            const float lh = app.model().look.line_h;
            CHECK(cw && cw->vp.pos.top == 12);   // the first line shown
            CHECK(eemacs::gui::find_window(app.model().tree, app.model().selected) == cw);
        }
        // the renamed tab's three panes came back too: switch to it and count them
        Model& mm = const_cast<Model&>(app.model());
        int notes_at = -1;
        for (std::size_t i = 0; i < mm.tabs.names.size(); ++i)
            if (mm.tabs.names[i] == "notes \"draft\"") notes_at = static_cast<int>(i);
        const int was = mm.tabs.current;
        mm.tabs.select(notes_at);
        eemacs::app::sync_tab_layout(mm);
        int panes = 0;
        eemacs::gui::for_each_window(mm.tree, [&](const eemacs::gui::Window&) { ++panes; });
        CHECK(panes == 3 && eemacs::gui::find_window(mm.tree, mm.selected) != nullptr);
        mm.tabs.select(was);
        eemacs::app::sync_tab_layout(mm);
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());
        const auto* w = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
        CHECK(w && w->display.numbers == eemacs::gui::LineNumbers::absolute);
        CHECK(w && !w->display.hl_line);
        const auto lock = app.model().locks.find(eemacs::core::Setting::hl_line);
        CHECK(lock != app.model().locks.end() && lock->second.line == 3);
        // the page shows it locked; clicking it changes nothing and says where to go
        mm.settings_tab = 1;   // Editor
        const auto page = eemacs::app::settings_page(app.model());
        bool shown = false;
        for (const auto& g : page.settings)
            for (const auto& s : g.items)
                if (s.title == "Highlight current line") shown = s.locked == "Set in init.el, line 3";
        CHECK(shown);
        eemacs::app::apply_setting(mm, eemacs::app::setting_index(eemacs::core::Setting::hl_line), 0);
        CHECK(!eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line);
        eemacs::app::apply_setting(mm, eemacs::app::setting_index(eemacs::core::Setting::line_numbers), 0);   // Relative (not locked)
        eemacs::app::persist_settings(mm);
    });
    // custom.el never takes over what init.el sets
    const auto saved = eemacs::core::load_custom(dir);
    CHECK(saved.get("display-line-numbers-type") == "'relative");
    CHECK(saved.get("global-hl-line-mode") == "t" || !saved.get("global-hl-line-mode"));
    eemacs::app::g_config_path.clear();
    eemacs::app::g_first_run = false;
    std::filesystem::remove_all(dir);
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

void test_wide_page_stable() {
    std::printf("page: a wide start page stays centred, frame after frame\n");
    // the page once sized itself from a viewport its own side padding shrank,
    // so a wide pane alternated between centred and left-aligned every frame
    with_app([](auto& app) {
        const auto pane = app.node_rect(encode(t_::TextArea{eemacs::gui::WindowId{2}}));
        CHECK(pane && pane->size.x > 1000);
        std::vector<float> xs;
        for (int i = 0; i < 6; ++i) {
            app.tick();
            if (const auto card = app.node_rect(encode(t_::PageAction{eemacs::gui::WindowId{2}, 0}))) xs.push_back(card->origin.x);
        }
        CHECK(xs.size() == 6);
        for (const float x : xs) CHECK(std::abs(x - xs.front()) < 0.5f);
        if (pane && !xs.empty()) {
            const float left = xs.front() - pane->origin.x;
            CHECK(left > pane->size.x * 0.2f);   // centred, not hugging the left edge
        }
    }, {2600, 900});
}

void test_problems_list() {
    std::printf("problems: the status bar's count opens the list; Enter jumps to the line\n");
    with_app([](auto& app) {
        // the status bar's problem count is a button (whichever window it reports on)
        std::optional<std::uint64_t> seg;
        for (std::uint16_t id = 1; id <= 4 && !seg; ++id) {
            const auto t = encode(t_::ModeLineSeg{eemacs::gui::WindowId{id}, eemacs::gui::ModeSeg::diagnostics});
            if (app.node_rect(t)) seg = t;
        }
        CHECK(seg.has_value());
        if (seg) app.click(*seg);
        CHECK(app.model().minibuffer && app.model().minibuffer->reading == eemacs::app::Reading::problem);
        const auto cands = eemacs::app::candidates(app.model());
        CHECK(cands.size() == 3 && cands[0].group == std::string("ERRORS"));
        CHECK(cands[0].annotation == "text_area.cpp:21");
        // the second one: a warning; Enter shows its line with point on its word
        const_cast<Model&>(app.model()).minibuffer->selected = 1;
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.tick();
        CHECK(!app.model().minibuffer);
        const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
        CHECK(w && w->buffer.name == "text_area.cpp" && w->vp.point.line == 18);
        const auto* msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text.starts_with("Warning: "));
        // C-c ! opens it from the keyboard too
        app.send(KeyMsg{key(mayag::Key::c, true)});
        mayag::KeyEvent bang = key(mayag::Key::n1);
        bang.mods.shift = true;
        app.send(KeyMsg{bang});
        CHECK(app.model().minibuffer && app.model().minibuffer->reading == eemacs::app::Reading::problem);
        app.send(KeyMsg{key(mayag::Key::escape)});
        app.tick();
        // F8 steps through them in buffer order (lines 19, 20, 21 in the GUI sample), then wraps
        const auto point_line = [&] {
            const auto* sw = eemacs::gui::find_window(app.model().tree, app.model().selected);
            return sw ? sw->vp.point.line : -1;
        };
        CHECK(point_line() == 18);   // still on the warning the list jumped to
        app.send(KeyMsg{key(mayag::Key::f8)});
        CHECK(point_line() == 19);
        app.send(KeyMsg{key(mayag::Key::f8)});
        CHECK(point_line() == 20);
        app.send(KeyMsg{key(mayag::Key::f8)});
        CHECK(point_line() == 18);
        const auto* wrapped = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(wrapped && wrapped->text.starts_with("Back to the first"));
        mayag::KeyEvent back = key(mayag::Key::f8);
        back.mods.shift = true;
        app.send(KeyMsg{back});   // Shift+F8: back to the last
        CHECK(point_line() == 20);
        app.send(KeyMsg{key(mayag::Key::g, false, true)});   // M-g p
        app.send(KeyMsg{key(mayag::Key::p)});
        CHECK(point_line() == 19);
    });
}

void test_tree_filter() {
    std::printf("panel filter: C-x p / then typing narrows the tree; Enter opens the best match\n");
    with_app([](auto& app) {
        // a window sends each printable key twice: the KeyEvent, then its TextEvent
        const auto type = [&](mayag::Key k, std::string_view text, bool ctrl = false) {
            app.send(KeyMsg{key(k, ctrl)});
            if (!ctrl) app.send(Typed{std::string(text)});
        };
        type(mayag::Key::x, "", true);
        type(mayag::Key::p, "p");
        type(mayag::Key::slash, "/");
        CHECK(app.model().tree_filter && app.model().tree_filter->query.empty());   // the "/" isn't typed in
        type(mayag::Key::t, "t");
        type(mayag::Key::a, "a");
        type(mayag::Key::c, "c");
        app.tick();
        CHECK(app.model().tree_filter && app.model().tree_filter->query == "tac");
        const auto s = eemacs::app::sidebar_of(app.model());
        CHECK(s.filter && s.filter->count.ends_with("file") || (s.filter && s.filter->count.ends_with("files")));
        bool has = false;
        for (const auto& r : s.rows) has = has || (r.name == "text_area.cpp" && !r.matches.empty());
        CHECK(has && !s.rows.empty() && s.rows.size() < 8);
        CHECK(app.node_rect(encode(t_::SidebarFilter{})).has_value());
        const auto issues = mayag::layout::audit(app.tree());
        if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 10).c_str());
        CHECK(issues.empty());
        app.send(KeyMsg{key(mayag::Key::enter)});
        const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
        CHECK(w && w->buffer.name == "text_area.cpp");
        CHECK(app.model().tree_filter && !app.model().tree_filter->typing);   // stays shown, keys back to the file
        // the panel's search button starts it again; Esc clears it
        app.click(encode(t_::SidebarFilter{}));
        CHECK(app.model().tree_filter->typing);
        app.send(KeyMsg{key(mayag::Key::escape)});
        CHECK(!app.model().tree_filter);
        // a '/' filters by folder: "tui/fr" leaves tui's frame.cpp, not gui's
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::filter_tree);
        app.send(Typed{"tui/fr"});
        const auto sf = eemacs::app::sidebar_of(app.model());
        int files = 0;
        for (const auto& r : sf.rows) files += r.dir ? 0 : 1;
        CHECK(files == 1 && !sf.rows.empty() && sf.rows[0].name == "tui" && !sf.rows[0].matches.empty());
        app.send(KeyMsg{key(mayag::Key::escape)});
    });
}

void test_change_card() {
    std::printf("hover: a gutter change mark's card says what the line was\n");
    with_app([](auto& app) {
        const auto ta = app.node_rect(encode(t_::TextArea{eemacs::gui::WindowId{1}}));
        CHECK(ta.has_value());
        if (!ta) return;
        const auto& l = app.model().look;
        if (auto* cw = eemacs::gui::find_window(const_cast<Model&>(app.model()).tree, eemacs::gui::WindowId{1})) cw->vp.pos = {};
        app.tick();
        const auto* w = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
        const float y = w ? w->vp.pos.y_of(17, l.line_h) + 0.5f * l.line_h : 17.5f * l.line_h;
        app.send(Moved{{ta->origin.x - 6, ta->origin.y + y}});   // line 18: modified
        app.send(HoverFire{app.model().hover_seq});
        CHECK(app.model().hover && app.model().hover->gutter && app.model().hover->word.beg.line == 17);
        if (app.model().hover) {
            const auto card = eemacs::app::hover_card(app.model(), *app.model().hover);
            CHECK(card && card->title == "Changed since the last commit");
            bool was = false;
            for (const auto& b : card ? card->body : std::vector<std::string>{}) was = was || b.find("Text& text") != std::string::npos;
            CHECK(was);
        }
        app.tick();
        const auto issues = mayag::layout::audit(app.tree());
        CHECK(issues.empty());
        // a gutter line without a mark: no card
        app.send(Moved{{ta->origin.x - 6, ta->origin.y + (w ? w->vp.pos.y_of(1, l.line_h) : l.line_h) + 0.5f * l.line_h}});
        CHECK(!app.model().hover_pending);
        // right-click the mark: its menu; Undo This Change puts lines 18-19 back, the warning on
        // 'cw' (line 19) goes with it, and the marks there are gone
        const std::string old17("    const Text& text = *vp.text;");
        app.send(Press{mayag::Pressed{.node = encode(t_::Gutter{eemacs::gui::WindowId{1}}),
                                      .local = {4, y}, .button = mayag::MouseButton::right}});
        app.tick();
        const auto* cm = std::get_if<overlay::ChangeMenu>(&app.model().overlay);
        CHECK(cm && cm->line == 17);
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());
        app.click(encode(t_::MenuItem{eemacs::gui::kChangeMenu, 1}));   // Undo This Change
        const auto* w1 = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
        CHECK(w1 && std::string(w1->vp.text->line(17)) == old17);
        bool marked = false;
        for (const auto& f : w1 ? w1->vp.fringe : std::vector<eemacs::gui::FringeAt>{}) marked = marked || f.line == 17 || f.line == 18;
        CHECK(!marked && w1->buffer.modified);
        CHECK(app.model().buffers[0].info.diagnostics.warnings == 1);   // 'cw' went with the old line
        const auto* msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text.starts_with("Put back 2 lines"));
        // C-/ brings the change back (the new text, its marks, the 'cw' warning); C-? undoes that again
        const std::string reverted17(w1->vp.text->line(17));
        mayag::KeyEvent undo_key = key(mayag::Key::slash, true);
        app.send(KeyMsg{undo_key});
        w1 = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
        CHECK(w1 && std::string(w1->vp.text->line(17)) != reverted17);
        bool back = false;
        for (const auto& f : w1 ? w1->vp.fringe : std::vector<eemacs::gui::FringeAt>{}) back = back || f.line == 17;
        CHECK(back && app.model().buffers[0].info.diagnostics.warnings == 2);
        msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text == "Undid putting back 2 lines");
        mayag::KeyEvent redo_key = key(mayag::Key::slash, true);
        redo_key.mods.shift = true;
        app.send(KeyMsg{redo_key});
        w1 = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
        CHECK(w1 && std::string(w1->vp.text->line(17)) == reverted17 && app.model().buffers[0].info.diagnostics.warnings == 1);
        app.send(KeyMsg{redo_key});   // nothing more to redo
        msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text == "Nothing to redo");
        // an added line can't be reverted in the preview: the item is greyed out, C-x v n says why
        auto& mm = const_cast<Model&>(app.model());
        mm.selected = eemacs::gui::WindowId{1};
        const_cast<eemacs::gui::Window*>(w1)->vp.point = {23, 0};
        (void)eemacs::app::run(mm, Command::revert_change);
        msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text.find("editing core") != std::string::npos);
        const auto entries = eemacs::app::change_menu_entries(app.model(), eemacs::gui::WindowId{1}, 23);
        const auto* undo = entries.size() > 1 ? std::get_if<eemacs::gui::menu::Item>(&entries[1]) : nullptr;
        CHECK(undo && !undo->enabled);
    });
}

void test_quit_prompt() {
    std::printf("quit: unsaved edits ask first; Esc keeps editing; after Save it just quits\n");
    with_app([](auto& app) {
        app.send(KeyMsg{key(mayag::Key::q, true)});   // nothing edited: no question (and this would quit)
        CHECK(app.finished());
    });
    with_app([](auto& app) {
        auto& mm = const_cast<Model&>(app.model());
        mm.selected = eemacs::gui::WindowId{1};
        eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1})->vp.point = {17, 0};
        (void)eemacs::app::run(mm, Command::revert_change);   // an edit
        app.send(KeyMsg{key(mayag::Key::q, true)});
        CHECK(!app.finished() && std::holds_alternative<overlay::QuitPrompt>(app.model().overlay));
        app.tick();
        CHECK(app.node_rect(encode(t_::ChooserOption{1})).has_value());
        CHECK(mayag::layout::audit(app.tree()).empty());
        CHECK(eemacs::app::quit_chooser(app.model(), 0).options[0].points[0] == "Unsaved: text_area.cpp");
        app.send(KeyMsg{key(mayag::Key::escape)});    // keep editing
        CHECK(!app.finished() && std::holds_alternative<overlay::None>(app.model().overlay));
        app.send(KeyMsg{key(mayag::Key::x, true)});    // C-x C-s: saved (in memory)
        app.send(KeyMsg{key(mayag::Key::s, true)});
        const auto* msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text.starts_with("Saved text_area.cpp") && !app.model().buffers[0].info.modified);
        CHECK(eemacs::app::unsaved_files(app.model()).empty());
        app.send(KeyMsg{key(mayag::Key::q, true)});    // now it just quits
        CHECK(app.finished());
    });
    with_app([](auto& app) {
        auto& mm = const_cast<Model&>(app.model());
        mm.selected = eemacs::gui::WindowId{1};
        eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1})->vp.point = {17, 0};
        (void)eemacs::app::run(mm, Command::revert_change);
        app.send(KeyMsg{key(mayag::Key::q, true)});
        app.tick();
        app.click(encode(t_::ChooserOption{1}));      // "Quit without saving"
        CHECK(app.finished());
    });
    // the window's close button goes through the same question
    with_app([](auto& app) {
        app.window().push(mayag::CloseRequest{});
        app.tick();
        CHECK(app.finished());                         // nothing edited: it closes
    });
    with_app([](auto& app) {
        auto& mm = const_cast<Model&>(app.model());
        mm.selected = eemacs::gui::WindowId{1};
        eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1})->vp.point = {17, 0};
        (void)eemacs::app::run(mm, Command::revert_change);
        app.window().push(mayag::CloseRequest{});
        app.tick();
        CHECK(!app.finished() && std::holds_alternative<overlay::QuitPrompt>(app.model().overlay));
        app.window().push(mayag::CloseRequest{});      // closing again while asked: quit
        app.tick();
        CHECK(app.finished());
    });
}

void test_prefix_popups() {
    std::printf("which-key: M-g and C-x p show their own keys; a nested prefix opens its popup\n");
    with_app([](auto& app) {
        app.send(KeyMsg{key(mayag::Key::g, false, true)});   // M-g
        const auto* wk = std::get_if<overlay::WhichKey>(&app.model().overlay);
        CHECK(wk && wk->prefix == "M-g");
        app.tick();
        CHECK(app.node_rect(encode(t_::WhichKeyEntry{1})).has_value());   // n, p
        CHECK(!app.node_rect(encode(t_::WhichKeyEntry{2})).has_value());
        app.click(encode(t_::WhichKeyEntry{0}));   // Next Problem
        const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
        CHECK(w && w->buffer.name == "text_area.cpp" && w->vp.point.line == 18);
        // C-x, then click "Project": its own popup (f, /), and C-x p's keys run
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.tick();
        std::size_t project = 0;
        for (std::size_t i = 0; i < eemacs::core::c_x_map().size(); ++i)
            if (eemacs::core::c_x_map()[i].key == "p") project = i;
        app.click(encode(t_::WhichKeyEntry{static_cast<std::uint16_t>(project)}));
        wk = std::get_if<overlay::WhichKey>(&app.model().overlay);
        CHECK(wk && wk->prefix == "C-x p" && app.model().keys == "C-x p");
        app.send(KeyMsg{key(mayag::Key::slash)});
        CHECK(app.model().tree_filter.has_value());
        app.send(KeyMsg{key(mayag::Key::escape)});
        // C-x t: its popup, then 2 (new), o (next), 0 (close)
        const auto cx_t = [&](mayag::Key k, bool shift = false) {
            app.send(KeyMsg{key(mayag::Key::x, true)});
            app.send(KeyMsg{key(mayag::Key::t)});
            mayag::KeyEvent e = key(k);
            e.mods.shift = shift;
            app.send(KeyMsg{e});
        };
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.send(KeyMsg{key(mayag::Key::t)});
        wk = std::get_if<overlay::WhichKey>(&app.model().overlay);
        CHECK(wk && wk->prefix == "C-x t");
        app.send(KeyMsg{key(mayag::Key::escape)});
        CHECK(app.model().keys.empty() && std::holds_alternative<overlay::None>(app.model().overlay));   // Esc cancels a prefix
        const auto before = app.model().tabs.names.size();
        const int start = app.model().tabs.current;
        cx_t(mayag::Key::n2);
        CHECK(app.model().tabs.names.size() == before + 1 && app.model().tabs.current == start + 1);
        const int added = app.model().tabs.current;
        cx_t(mayag::Key::o);
        CHECK(app.model().tabs.current == (added + 1) % static_cast<int>(before + 1));
        cx_t(mayag::Key::o, true);   // C-x t O: back
        CHECK(app.model().tabs.current == added);
        cx_t(mayag::Key::n1);
        CHECK(app.model().tabs.names.size() == 1);
        const auto* msg = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
        CHECK(msg && msg->text.starts_with("Closed "));
        // each tab keeps its own windows: a new tab is one window; splitting it
        // leaves the first tab's layout as it was, and switching back restores it
        int panes_main = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++panes_main; });
        cx_t(mayag::Key::n2);
        int panes = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++panes; });
        CHECK(panes == 1);
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::split_right);
        (void)eemacs::app::run(const_cast<Model&>(app.model()), Command::split_below);
        cx_t(mayag::Key::o);   // back to the first tab
        panes = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++panes; });
        CHECK(panes == panes_main);
        cx_t(mayag::Key::o);   // and the new tab's three windows are still there
        panes = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++panes; });
        CHECK(panes == 3);
        CHECK(eemacs::gui::find_window(app.model().tree, app.model().selected) != nullptr);
        cx_t(mayag::Key::n0);   // close it: the first tab's layout again
        panes = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++panes; });
        CHECK(panes == panes_main && app.model().tab_layouts.empty());
        // C-x v: "Version Control" opens its own popup; ] steps through the changed lines
        Model& mm = const_cast<Model&>(app.model());
        eemacs::gui::Window* code = nullptr;
        eemacs::gui::for_each_window(mm.tree, [&](const eemacs::gui::Window& cw) {
            if (!code && cw.buffer.name == "text_area.cpp") code = eemacs::gui::find_window(mm.tree, cw.id);
        });
        CHECK(code != nullptr);
        if (code) {
            mm.selected = code->id;
            code->vp.point = {0, 0};
            const auto cx_v = [&](mayag::Key k) {
                app.send(KeyMsg{key(mayag::Key::x, true)});
                app.send(KeyMsg{key(mayag::Key::v)});
                app.send(KeyMsg{key(k)});
            };
            app.send(KeyMsg{key(mayag::Key::x, true)});
            app.send(KeyMsg{key(mayag::Key::v)});
            wk = std::get_if<overlay::WhichKey>(&app.model().overlay);
            CHECK(wk && wk->prefix == "C-x v");
            app.send(KeyMsg{key(mayag::Key::escape)});
            std::vector<int> lines;
            for (int i = 0; i < 4; ++i) {
                cx_v(mayag::Key::bracket_right);
                const auto* sw = eemacs::gui::find_window(app.model().tree, app.model().selected);
                lines.push_back(sw ? sw->vp.point.line : -1);
            }
            CHECK(lines == std::vector<int>({17, 23, 26, 17}));   // modified, added, removed, then wraps
            cx_v(mayag::Key::equal);
            const auto* sum = std::get_if<eemacs::gui::echo::Message>(&app.model().echo);
            CHECK(sum && sum->text.starts_with("3 changes"));
        }
    });
}

/// A stand-in engine: replays the snapshots a test builds, records the keys.
struct FakeEngine final : eemacs::core::EngineLink {
    std::shared_ptr<const eemacs::core::Snapshot> snap = std::make_shared<eemacs::core::Snapshot>();
    std::vector<eemacs::core::Key> keys;
    std::string typed;
    std::pair<int, int> size{0, 0};
    std::vector<std::string> posted;
    void send(const eemacs::core::Key& k) override { keys.push_back(k); }
    void type(std::string_view s) override { typed += s; }
    std::shared_ptr<const eemacs::core::Snapshot> snapshot() const override { return snap; }
    void resize(int c, int l, int, int) override { size = {c, l}; }
    void set_on_publish(std::function<void()>) override {}
    void post(std::string lisp) override { posted.push_back(std::move(lisp)); }
};

[[nodiscard]] eemacs::core::BufferView buffer_of(std::uint64_t id, std::string name, std::string text) {
    eemacs::core::BufferView b;
    b.id = id;
    b.file = "/tmp/" + name;
    b.mode = "C";
    b.doc = eemacs::core::Document::from(text, eemacs::core::lang_for(name));
    b.name = std::move(name);
    return b;
}

void test_engine_frame() {
    std::printf("engine: the frame draws the engine's buffers and windows; keys go to Lisp\n");
    FakeEngine fake;
    {
        auto s = std::make_shared<eemacs::core::Snapshot>();
        s->selected = 1;
        s->layout = {.kind = eemacs::core::Layout::Kind::window, .window = 1};
        s->buffers.push_back(buffer_of(7, "hello.c", "int main() {\n  return 0;\n}\n"));
        s->windows.push_back({.id = 1, .buffer = 7, .point = {1, 2}});
        s->echo = "Wrote /tmp/hello.c";
        fake.snap = s;
    }
    eemacs::app::g_engine = &fake;
    with_app([&](auto& app) {
        // the engine's one window, its buffer, point and echo
        const auto* w = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
        CHECK(w && w->buffer.name == "hello.c" && w->vp.point == (Pos{1, 2}) && w->vp.text->line(0) == "int main() {");
        CHECK(w && w->selected && w->buffer.major_mode == "C");
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());

        // every key goes to Lisp, with Emacs's names; plain text arrives as text
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.send(KeyMsg{key(mayag::Key::f, true)});
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.send(KeyMsg{key(mayag::Key::f, false, true)});
        app.send(KeyMsg{key(mayag::Key::a)});   // printable: its text comes as Typed
        app.send(Typed{"\u00e9a"});
        CHECK(fake.keys.size() == 4);
        if (fake.keys.size() == 4) {
            CHECK(fake.keys[0].ch == U'x' && fake.keys[0].ctrl);
            CHECK(fake.keys[1].ch == U'f' && fake.keys[1].ctrl);
            CHECK(fake.keys[2].name == "return");
            CHECK(fake.keys[3].ch == U'f' && fake.keys[3].meta);
        }
        CHECK(fake.typed == "\u00e9a");
        CHECK(app.model().undo.depth() == 0);   // the bench's reducers didn't run

        // a press in the text moves Lisp's point there; the wheel scrolls here and tells Lisp
        const auto ta = encode(t_::TextArea{eemacs::gui::WindowId{1}});
        app.send(Press{mayag::Pressed{.node = ta, .local = {200, app.model().look.line_h * 1.5f}}});
        CHECK(!fake.posted.empty() && fake.posted.back().starts_with("(eemacs-click 1 1 "));
        app.send(Wheel{mayag::Scrolled{.node = ta, .local = {100, 100}, .delta = {0, -60}}});
        CHECK(!fake.posted.empty() && fake.posted.back().starts_with("(eemacs-scroll-to 1 "));
        CHECK(app.model().undo.depth() == 0);

        // Lisp split the window and opened the minibuffer: the frame follows
        auto s = std::make_shared<eemacs::core::Snapshot>(*fake.snap);
        s->layout = eemacs::core::Layout{.kind = eemacs::core::Layout::Kind::side_by_side, .window = 0,
                                         .kids = {eemacs::core::Layout{.window = 1}, eemacs::core::Layout{.window = 2}}};
        s->windows.push_back({.id = 2, .buffer = 7, .point = {0, 0}});
        s->selected = 2;
        s->minibuffer = eemacs::core::MinibufferView{"Find file: ", "/tmp/he", 7};
        fake.snap = s;
        app.send(EngineFrame{});
        int windows = 0;
        eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++windows; });
        CHECK(windows == 2 && app.model().selected == eemacs::gui::WindowId{2});
        const auto e = eemacs::app::engine_echo(app.model());
        const auto* p = std::get_if<eemacs::gui::echo::Prompt>(&e);
        CHECK(p && p->minibuffer.prompt == "Find file: " && p->minibuffer.input == "/tmp/he");
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());

        // a completing M-x: Emacs Mode lists symbols under the prompt; a
        // beginner gets the palette with plain titles and keyboard keys
        s = std::make_shared<eemacs::core::Snapshot>(*fake.snap);
        s->minibuffer = eemacs::core::MinibufferView{.prompt = "M-x ", .input = "fi", .cursor = 2, .total = 40,
                                                     .selected = 0, .offset = 0, .category = "command",
                                                     .rows = {{"find-file", "Edit file FILENAME.", "C-x C-f", {0, 1}},
                                                              {"fill-paragraph", "Fill paragraph at or after point.", "M-q", {0, 1}}},
                                                     .completing = true};
        fake.snap = s;
        app.send(EngineFrame{});
        auto& mm = const_cast<Model&>(app.model());
        mm.profile = Profile::emacs;
        const auto em = eemacs::app::engine_echo(app.model());
        const auto* pe = std::get_if<eemacs::gui::echo::Prompt>(&em);
        CHECK(pe && pe->completions && pe->completions->total == 40 && pe->completions->candidates.size() == 2);
        CHECK(pe && pe->completions && pe->completions->candidates[0].text == "find-file" &&
              pe->completions->candidates[0].keys == std::optional<std::string>("C-x C-f"));
        CHECK(pe && pe->minibuffer.count == std::optional<std::string>("1/40"));
        CHECK(!eemacs::app::engine_palette(app.model()));
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());
        mm.profile = Profile::beginner;
        const auto pal = eemacs::app::engine_palette(app.model());
        CHECK(pal && pal->list.candidates.size() == 2 && pal->list.candidates[0].text != "find-file");
        CHECK(pal && pal->list.candidates[0].keys && pal->list.candidates[0].keys->find("C-") == std::string::npos);
        CHECK(pal && pal->list.candidates[1].text == "Fill paragraph");
        CHECK(std::holds_alternative<eemacs::gui::echo::Idle>(eemacs::app::engine_echo(app.model())));
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());
        // a click on a candidate selects it in Lisp; a double click accepts it
        app.send(Click{mayag::Clicked{.node = encode(t_::Candidate{1}), .count = 1}});
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-complete-select 1)");
        app.send(Click{mayag::Clicked{.node = encode(t_::Candidate{1}), .count = 2}});
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-complete-accept 1)");

        // the menu bar's search box and editing commands run in Lisp; so does a
        // theme (a deftheme Lisp loads; the frame draws Lisp's faces)
        app.send(Click{mayag::Clicked{.node = encode(t_::CommandSearch{})}});
        CHECK(!fake.posted.empty() && fake.posted.back().find("(call-interactively 'execute-extended-command)") != std::string::npos);
        const auto before = fake.posted.size();
        const auto theme = app.model().theme;
        (void)eemacs::app::run(mm, eemacs::core::Command::next_theme);
        CHECK(fake.posted.size() == before + 1 && fake.posted.back().starts_with("(eemacs-load-theme '") && app.model().theme != theme);
        (void)eemacs::app::run(mm, eemacs::core::Command::split_right);
        CHECK(fake.posted.size() == before + 2 && fake.posted.back().find("split-window-right") != std::string::npos);

        // point jumping far down: the window follows it
        std::string big;
        for (int i = 0; i < 500; ++i) big += "line " + std::to_string(i) + "\n";
        s = std::make_shared<eemacs::core::Snapshot>(*fake.snap);
        s->minibuffer.reset();
        s->buffers[0] = buffer_of(7, "hello.c", big);
        s->windows[1].point = {400, 0};
        fake.snap = s;
        app.send(EngineFrame{});
        app.tick();
        const auto* w2 = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{2});
        CHECK(w2 && w2->vp.pos.top > 300 && w2->vp.pos.top <= 400);

        // kill-emacs: the frame quits (nothing left to draw)
        s = std::make_shared<eemacs::core::Snapshot>(*fake.snap);
        s->alive = false;
        fake.snap = s;
        app.send(EngineFrame{});
    });
    eemacs::app::g_engine = nullptr;
}

void test_typing() {
    std::printf("typing: text, Enter, Backspace edit the buffer; problems move with their lines; undo; paste\n");
    with_app([](auto& app) {
        auto& mm = const_cast<Model&>(app.model());
        mm.selected = eemacs::gui::WindowId{1};
        auto* w = eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1});
        CHECK(w && w->buffer.name == "text_area.cpp");
        if (!w) return;
        const auto* b = eemacs::app::buffer_named(app.model(), "text_area.cpp");
        const std::string line0(b->text->line(0));
        const int lines = b->text->line_count();
        const auto before = eemacs::app::problems_now(app.model());
        w->vp.point = {0, 0};
        app.send(Typed{"h"});
        app.send(Typed{"i"});
        b = eemacs::app::buffer_named(app.model(), "text_area.cpp");
        CHECK(b->text->line(0) == "hi" + line0 && w->vp.point.col == 2 && app.model().undo.depth() == 1);
        app.send(KeyMsg{key(mayag::Key::enter)});   // splits line 0 after "hi": everything below moves down
        b = eemacs::app::buffer_named(app.model(), "text_area.cpp");
        const auto after = eemacs::app::problems_now(app.model());
        CHECK(b->text->line_count() == lines + 1 && after.size() == before.size());
        bool moved = after.size() == before.size();
        for (std::size_t i = 0; moved && i < after.size(); ++i) moved = after[i].line == before[i].line + 1;
        CHECK(moved && w->vp.diagnostics.size() == after.size());
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());
        app.send(KeyMsg{key(mayag::Key::backspace)});   // joins it back
        b = eemacs::app::buffer_named(app.model(), "text_area.cpp");
        CHECK(b->text->line_count() == lines && b->text->line(0) == "hi" + line0);
        app.send(KeyMsg{key(mayag::Key::slash, true)});   // C-/ three times: back to the start
        app.send(KeyMsg{key(mayag::Key::slash, true)});
        app.send(KeyMsg{key(mayag::Key::slash, true)});
        b = eemacs::app::buffer_named(app.model(), "text_area.cpp");
        CHECK(b->text->line(0) == line0 && eemacs::app::problems_now(app.model()).size() == before.size());
        // a paste is one step; the unsaved dot follows
        w->vp.point = {0, 0};
        app.send(eemacs::app::Pasted{"x\ny"});
        b = eemacs::app::buffer_named(app.model(), "text_area.cpp");
        CHECK(b->text->line(0) == "x" && b->text->line(1) == "y" + line0 && b->info.modified);
        CHECK(!eemacs::app::unsaved_files(app.model()).empty());
        // the change card says what the line was; the pasted line after it is added
        CHECK(std::ranges::any_of(b->changes, [&](const eemacs::core::LineState& s) {
            return s.line == 0 && s.kind == eemacs::core::ChangeKind::modified && s.was.size() == 1 && s.was[0] == line0;
        }));
        CHECK(std::ranges::any_of(b->changes, [](const eemacs::core::LineState& s) {
            return s.line == 1 && s.kind == eemacs::core::ChangeKind::added;
        }));
    });
}

void test_every_setting() {
    std::printf("settings: every one is on the page, does something, and comes back from custom.el\n");
    using S = eemacs::core::Setting;
    with_app([](auto& app) {
        auto& mm = const_cast<Model&>(app.model());
        // every offered setting is on exactly one tab of the page
        const auto ids = eemacs::core::offered_settings(eemacs::core::Frontend::gui);
        std::size_t rows = 0;
        for (int t = 0; t < static_cast<int>(eemacs::core::setting_tabs().size()); ++t) {
            mm.settings_tab = t;
            for (const auto& g : eemacs::app::settings_page(mm).settings) rows += g.items.size();
        }
        CHECK(rows == ids.size() && ids.size() >= 25);
        app.tick();
        const auto l0 = app.model().look;
        const float panel0 = l0.sidebar_w;
        // the look: bigger type, roomier lines, square corners, a bar caret, a wide panel
        eemacs::app::change_setting(mm, S::ui_font_size, 3);
        eemacs::app::change_setting(mm, S::code_font_size, 4);
        eemacs::app::change_setting(mm, S::line_spacing, 2);
        eemacs::app::change_setting(mm, S::corners, 0);
        eemacs::app::change_setting(mm, S::cursor_style, 1);
        eemacs::app::change_setting(mm, S::panel_width, 2);
        for (int i = 0; i < 4; ++i) app.tick();   // widths measured last frame settle
        const auto& l = app.model().look;
        CHECK(l.ui > l0.ui && l.code > l0.code && l.line_h > l0.line_h && l.menu_h > l0.menu_h);
        CHECK(l.radius < l0.radius && l.caret == eemacs::gui::Look::Caret::bar && l.sidebar_w > panel0);
        {
            const auto issues = mayag::layout::audit(app.tree());
            if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 10).c_str());
            CHECK(issues.empty());
        }
        // the chrome: no menu bar, workspace tabs always, a mode line per pane, no key hints
        eemacs::app::change_setting(mm, S::menu_bar, 0);
        eemacs::app::change_setting(mm, S::workspace_tabs, 1);
        eemacs::app::change_setting(mm, S::status_bar, 2);
        eemacs::app::change_setting(mm, S::which_key, 0);
        eemacs::app::change_setting(mm, S::fill_width, 3);
        eemacs::app::change_setting(mm, S::hover_cards, 0);
        const auto f = eemacs::app::frame(app.model());
        CHECK(!f.menu_bar && f.tab_bar && !f.echo.status);
        bool mode_lines = true;
        eemacs::gui::for_each_window(f.windows.root, [&](const eemacs::gui::Window& w) { mode_lines = mode_lines && w.mode_line; });
        CHECK(mode_lines);
        CHECK(eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.fill_column == 120);
        CHECK(!eemacs::app::hover_delay(app.model()));
        app.send(KeyMsg{key(mayag::Key::x, true)});   // C-x: waits, but no popup
        CHECK(std::holds_alternative<overlay::WhichKey>(app.model().overlay));
        CHECK(eemacs::app::frame(app.model()).floats.empty());
        app.send(KeyMsg{key(mayag::Key::escape)});
        app.tick();
        CHECK(mayag::layout::audit(app.tree()).empty());
        // shadows and animations off: the theme is flat and still
        eemacs::app::change_setting(mm, S::shadows, 0);
        eemacs::app::change_setting(mm, S::animations, 0);
        CHECK(eemacs::app::App::theme(app.model()).depth_scale == 0.0f && eemacs::app::App::theme(app.model()).motion_scale == 0.0f);
        // all of it is written to custom.el as Emacs variables, and read back
        const auto snap = eemacs::app::settings_snapshot(app.model());
        CHECK(snap.get("eemacs-ui-font-size") == "16" && snap.get("line-spacing") == "0.5");
        CHECK(snap.get("menu-bar-mode") == "nil" && snap.get("tab-bar-show") == "t" && snap.get("cursor-type") == "'bar");
        CHECK(snap.get("fill-column") == "120" && snap.get("eldoc-idle-delay") == "nil" && snap.get("eemacs-shadows") == "nil");
        eemacs::app::Model fresh = eemacs::app::initial_model();
        CHECK(eemacs::app::restore_settings(fresh, snap));
        CHECK(fresh.prefs.ui_font_size == 3 && fresh.prefs.code_font_size == 4 && fresh.prefs.corners == 0 &&
              !fresh.prefs.menu_bar && fresh.prefs.status_bar == 2 && fresh.prefs.panel_width == 2 && !fresh.prefs.shadows);
    });
    // init.el's numbers snap to the nearest option
    CHECK(eemacs::core::setting_parse(S::fill_width, "90") == 1 && eemacs::core::setting_parse(S::code_font_size, "15").has_value());
}

} // namespace

int main() {
    test_target_codec();
    test_themes();
    test_lisp_faces();
    test_tree_algebra();
    test_frame_renders();
    test_work_budget();
    test_mouse();
    test_chrome_clicks();
    test_profiles();
    test_hover();
    test_persist();
    test_narrow();
    test_wide_page_stable();
    test_problems_list();
    test_tree_filter();
    test_prefix_popups();
    test_change_card();
    test_quit_prompt();
    test_typing();
    test_every_setting();
    test_engine_frame();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
