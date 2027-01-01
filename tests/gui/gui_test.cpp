// eemacs-gui-tests — the GUI's logic and its pixels, with no window.
//
// Drives the REAL program headlessly (software rasteriser): sends real
// messages and gestures, then asserts on the model, the laid-out tree (node
// rects, accessibility, layout audit) and the framebuffer's actual pixels —
// so "the cursor is drawn in the theme's cursor face" is checked, not assumed.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <string>
#include <thread>

#include <sys/socket.h>
#include <unistd.h>

#include "editor/images.hpp"
#include "editor/pdf.hpp"
#include "editor/program.hpp"

#include <eemacs/gui/gui.hpp>
#include <eemacs/gui/widgets/controls/prose/prose.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sticky/sticky.hpp>

#include <mayag/widget/terminal_view.hpp>

namespace {

using namespace eemacs::app;

/// Nothing overflows or overlaps in the laid-out tree; what does is printed.
[[nodiscard]] bool audit_clean(const mayag::Node& tree) {
    const auto issues = mayag::layout::audit(tree);
    if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 10).c_str());
    return issues.empty();
}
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

/// The model was changed behind the app's back: a frame of it (a tick draws
/// only when something happened, and nothing need have).
template <class A>
void redraw(A& app) { app.send(eemacs::app::Drag{mayag::Dragged{}}); }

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

/// Text that wraps in a box with a widest width is measured at that width: the
/// box is as tall as its lines (a tooltip was smaller than its text).
void test_wrapped_height() {
    using namespace mayag::dsl;
    std::printf("layout: a box with a widest width is as tall as the text that wraps in it\n");
    const auto stack = eemacs::app::fonts();
    mayag::typo::StackMeasurer measurer{*stack};
    const std::string long_text = "Shows the names and types the language server knows between the words of the code, or stops showing them";
    const auto tall = [&](mayag::Node n) { return mayag::layout::measure(n, mayag::layout::Constraints{1440, 900}, measurer); };
    const auto one = tall((text_owned(std::string("Shows")) | font(12) | wrap_text).build());
    const auto text = tall((text_owned(long_text) | font(12) | wrap_text | max_size(280, 190)).build());
    const auto exact = tall((text_owned(long_text) | font(12) | wrap_text | width(280)).build());
    CHECK(text.y > one.y * 2.5f && std::abs(text.y - exact.y) < 1.0f && text.x <= 280.5f);
    const auto box = tall((v(text_owned(long_text) | font(12) | wrap_text) | pad(5, 10) | max_size(300, 400)).build());
    CHECK(std::abs(box.y - exact.y - 10) < 1.0f);
}

/// The completion list is one width whatever is in it, and as wide as it says:
/// it stands still while the word is typed: as wide as what is in it needs, and never narrower for the same word.
void test_steady_popup() {
    std::printf("completion: the list is as wide as it needs, and doesn't narrow under the typing\n");
    using namespace eemacs::gui;
    const auto stack = eemacs::app::fonts();
    mayag::typo::StackMeasurer measurer{*stack};
    const mayag::Theme theme = themes::eemacs_mocha.chrome;
    mayag::Ctx c;
    c.size = {1440, 900};
    c.theme = theme;
    c.text_measurer = &measurer;
    const Look l = Look::of(c, themes::eemacs_mocha, {});
    CompletionPopup::Columns fitted{0, false};
    const auto wide = [&](std::vector<CompletionItem> items) {
        CompletionPopup p{.look = l, .items = std::move(items), .rows = 10};
        p.columns = fitted = p.fit(fitted);
        const float w = p.width();
        CHECK(std::abs(w - mayag::layout::measure(p.view(c), mayag::layout::Constraints{1440, 900}, measurer).x) < 12);
        return mayag::layout::measure(p.view(c), mayag::layout::Constraints{1440, 900}, measurer).x;
    };
    const float a = wide({{.label = "i"}}), b = wide({{.label = "std::ranges::transform_view<typename Range, typename Fn>", .annotation = "a type with a long name of its own"}, {.label = "x"}});
    const float back = wide({{.label = "i"}});
    CHECK(a < 300 && b > a + 200 && back == b);
}

/// Where a picture lies in its pane, and how large.
void test_picture_zoom() {
    using eemacs::gui::Picture;
    eemacs::gui::DocState d;
    d.natural = {4000, 2000};
    const mayag::Vec2 pane{1000, 800};
    CHECK(std::abs(Picture::fit(d, pane) - 936.0f / 4000) < 1e-4f);
    CHECK(std::abs(Picture::fill(d, pane) - 0.4f) < 1e-4f);
    const auto o = Picture::origin(d, pane);
    CHECK(std::abs(o.x - 32) < 0.1f && std::abs(o.y - (32 + (800 - 64 - 36 - 468) / 2.0f)) < 0.1f);
    d.zoom = 1;
    CHECK((Picture::origin(d, pane) == mayag::Vec2{32, 32}));
}

/// A key held down over large pictures: few are read at once, and none that was gone past.
void test_picture_turns() {
    std::printf("pictures: whose turn it is to be read\n");
    using eemacs::app::PictureTurns;
    using Key = PictureTurns::Key;
    PictureTurns t;
    const auto key = [](std::uint64_t i) { return Key{i, 640, 427}; };
    const auto ask = [&](std::uint64_t i) { t.ask({{.key = i}, 640, 427}); };
    std::set<Key> read, dropped;
    std::size_t most = 0;
    // thirty keys, and only at every tenth is one of those being read done
    std::vector<Key> reading;
    for (std::uint64_t i = 1; i <= 30; ++i) {
        ask(i);
        for (const Key& k : t.look({key(i)}, {key(i + 1)})) dropped.insert(k);
        while (const auto j = t.next()) read.insert(j->key()), reading.push_back(j->key());
        most = std::max(most, t.reading());
        CHECK(t.waiting() <= 1);
        if (i % 10 == 0) {
            CHECK(t.done(reading.front()));
            reading.erase(reading.begin());
        }
    }
    CHECK(most == PictureTurns::kAtOnce);
    CHECK(dropped.size() > 20 && read.size() < 6);
    for (const Key& k : dropped) CHECK(!read.contains(k));
    // the last one is read as soon as there is a place
    while (const auto j = t.next()) read.insert(j->key()), reading.push_back(j->key());
    CHECK(read.contains(key(30)) && t.waiting() == 0);
    for (const Key& k : reading) CHECK(t.done(k));
    CHECK(t.reading() == 0 && !t.done(key(30)));

    // the one looked at before those beside it, and these one at a time: a place is left for the next key
    for (const std::uint64_t i : {42, 41, 40}) ask(i);
    CHECK(t.look({key(40)}, {key(41), key(42)}).empty());
    const auto first = t.next(), second = t.next();
    CHECK(first && first->key() == key(40) && second && second->key() == key(41));
    CHECK(t.done(key(40)) && !t.next());
    CHECK(t.done(key(41)));
    const auto third = t.next();
    CHECK(third && third->key() == key(42));
    // gone past while it was read: whoever gets it can tell
    CHECK(t.look({key(50)}, {}).empty() && !t.wanted(key(42)) && t.wanted(key(50)));
}

/// The picture formats Emacs's own Lisp draws with: XPM (its icons, games),
/// XBM, PBM and PPM.
void test_lisp_pictures() {
    std::printf("images: XPM with its colour symbols, XBM and PBM in the text's colour, PPM\n");
    using eemacs::core::ImageSpec;
    std::uint64_t key = 0xA11CE;
    const auto spec = [&](std::string type, std::string data) {
        ImageSpec s{.key = ++key, .type = std::move(type), .data = std::make_shared<const std::string>(std::move(data))};
        s.ink = "#112233";
        return s;
    };
    const auto px = [](const mayag::ImageData& d, int x, int y) {
        const auto o = static_cast<std::size_t>(y * d.width + x) * 4;
        return std::array<int, 4>{d.rgba[o], d.rgba[o + 1], d.rgba[o + 2], d.rgba[o + 3]};
    };
    using C = std::array<int, 4>;
    const auto xpm = spec("xpm", "/* XPM */\nstatic char *x[] = {\n/* size */ \"3 2 3 1\",\n\"  c None\",\n\". C #0000ff c red\",\n\"+ c light slate gray m black\",\n\" .+\",\n\"+. \"};");
    CHECK(measure_image(xpm) == std::pair(3.0f, 2.0f));
    if (const auto d = decode_image(xpm, 3, 2); d.width == 3 && d.height == 2) {
        CHECK(px(d, 0, 0) == (C{0, 0, 0, 0}) && px(d, 1, 0) == (C{0, 0, 255, 255}) && px(d, 1, 1) == (C{0, 0, 255, 255}) && px(d, 2, 0)[3] == 255);
    } else CHECK(false);
    CHECK(decode_image(spec("xpm", "/* XPM */ {\"9 9 1 1\",\"a c red\",\"aaa\"};"), 9, 9).width == 0);   // cut short: nothing, not a crash
    const auto xbm = spec("xbm", "#define a_width 9\n#define a_height 1\nstatic char a_bits[] = { 0x01, 0x01 };");
    CHECK(measure_image(xbm) == std::pair(9.0f, 1.0f));
    if (const auto d = decode_image(xbm, 9, 1); d.width == 9)
        CHECK(px(d, 0, 0) == (C{0x11, 0x22, 0x33, 255}) && px(d, 1, 0)[3] == 0 && px(d, 8, 0) == (C{0x11, 0x22, 0x33, 255}));
    else CHECK(false);
    const auto pbm = decode_image(spec("pbm", "P1\n# a comment\n2 1\n1 0"), 2, 1);
    CHECK(pbm.width == 2 && px(pbm, 0, 0) == (C{0x11, 0x22, 0x33, 255}) && px(pbm, 1, 0) == (C{255, 255, 255, 255}));
    const auto ppm = decode_image(spec("pbm", std::string("P6 1 1 255\n") + "\x0a\x14\x1e"), 1, 1);
    CHECK(ppm.width == 1 && px(ppm, 0, 0) == (C{10, 20, 30, 255}));
    // an SVG that names no colour is in the text's
    const auto svg = decode_image(spec("svg", "<svg xmlns='http://www.w3.org/2000/svg' width='4' height='4'><rect width='4' height='4'/></svg>"), 4, 4);
    CHECK(svg.width == 4 && px(svg, 2, 2) == (C{0x11, 0x22, 0x33, 255}));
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
        // what programs print in colour in the terminal is the theme's too (Emacs's blue is for a white window)
        CHECK(lisp.find("'(ansi-color-blue ((t (:foreground \"#") != std::string::npos &&
              lisp.find("'(ansi-color-bright-red ((t (") != std::string::npos);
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

void test_tall_menu() {
    std::printf("menus: one taller than the window scrolls, by wheel and by key\n");
    with_app([](auto& app) {
        const auto click_title = [&] { app.click(encode(t_::MenuTitle{eemacs::gui::MenuId{4}})); for (int i = 0; i < 20; ++i) app.tick(); };
        const auto& s = *app.model().menu_scroll;
        const auto item = [&](std::uint8_t i) { return app.node_rect(encode(t_::MenuItem{eemacs::gui::MenuId{4}, i})); };
        click_title();
        CHECK(app.model().open_menu == eemacs::gui::MenuId{4});
        CHECK(s.max_offset.y > 50 && s.offset.y == 0);
        const auto over = item(2);
        CHECK(over.has_value());
        if (!over) return;
        app.window().push(mayag::ScrollEvent{.delta = {0, -60}, .position = over->center()});
        app.tick();
        CHECK(s.offset.y == 60);
        // Up, from nothing chosen: the last item, and it is in the window
        app.send(KeyMsg{key(mayag::Key::up)});
        for (int i = 0; i < 20; ++i) app.tick();
        CHECK(app.model().menu_sel.has_value());
        if (const auto last = app.model().menu_sel ? item(static_cast<std::uint8_t>(*app.model().menu_sel)) : std::nullopt) CHECK(last->bottom() < 420 && s.offset.y > 60);
        else CHECK(false);
        // opened again, it is at its top
        app.send(KeyMsg{key(mayag::Key::escape)});
        app.tick();
        click_title();
        CHECK(s.offset.y == 0);
    }, {1280, 420});
}

void test_chrome_clicks() {
    std::printf("chrome: menus, which-key, M-x, theme switch, popups at point\n");
    with_app([](auto& app) {
        // menu title opens its dropdown, an item runs its command
        app.click(encode(t_::MenuTitle{eemacs::gui::MenuId{2}}));
        CHECK(app.model().open_menu == eemacs::gui::MenuId{2});
        CHECK(app.node_rect(encode(t_::MenuItem{eemacs::gui::MenuId{2}, 6})).has_value());
        const bool hl = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1})->display.hl_line;
        app.click(encode(t_::MenuItem{eemacs::gui::MenuId{2}, 7}));   // "Highlight Current Line" (after Project Panel, Outline Panel, Terminal, New Terminal, —, DISPLAY, Line Numbers)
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
        const auto& vivendi = eemacs::gui::themes::at(1);   // the next theme in the catalogue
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
        CHECK(audit_clean(app.tree()));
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
        // a few favourites are tiles under the row, a click each; every theme is in the dropdown
        {
            namespace th = eemacs::gui::themes;
            using Grid = eemacs::gui::ThemeGrid;
            const auto win = eemacs::gui::WindowId{2};
            const auto part = [&](std::uint16_t o) { return encode(t_::PageSetting{win, 0, o}); };
            const auto dracula = th::index_of("dracula"), glass = th::index_of("eemacs-glass"), brutal = th::index_of("eemacs-brutal"),
                       night = th::index_of("3024-night");
            // every theme mayag can draw is there: the catalogue's own, mayag's looks, each terminal colour scheme
            CHECK(th::count() > 600 && glass && brutal && night && dracula);
            if (glass && brutal && night && dracula) {
                const auto tile = [&](std::size_t i) { return part(static_cast<std::uint16_t>(i)); };
                CHECK(th::kind(*glass) == th::Kind::look && th::kind(*night) == th::Kind::scheme && th::dark(*night) && !th::dark(*brutal));
                CHECK(th::kind(*dracula) == th::Kind::editor);   // drawn by hand: the scheme of that name isn't a second one
                CHECK(th::at(*night).bg_window != th::at(*glass).bg_window);
                Model& mm = const_cast<Model&>(app.model());
                // a favourite: one click
                CHECK(app.node_rect(tile(*dracula)).has_value() && !app.node_rect(tile(*night)).has_value());
                app.click(tile(*dracula));
                CHECK(mm.theme == *dracula);
                // the button opens the dropdown on the theme in use; the keys are its search box's
                CHECK(app.node_rect(part(Grid::kDropdown)).has_value() && !app.node_rect(part(Grid::kSearch)).has_value());
                app.send(Click{mayag::Clicked{.node = part(Grid::kDropdown)}});
                app.tick();
                CHECK(mm.theme_browse.typing && app.node_rect(part(Grid::kSearch)).has_value() && audit_clean(app.tree()));
                app.send(Typed{"3024 ni"});
                app.tick();
                CHECK(mm.theme_browse.query == "3024 ni" && app.node_rect(tile(*night)).has_value() && !app.node_rect(tile(*glass)).has_value());
                // Down tries the first one on: the window wears it, the setting hasn't changed
                app.send(KeyMsg{key(mayag::Key::down)});
                app.tick();
                CHECK(mm.hover_theme == night && mm.theme == *dracula && eemacs::app::current_theme(mm).name == "3024-night");
                app.send(KeyMsg{key(mayag::Key::enter)});   // Enter keeps it, and the dropdown closes
                app.tick();
                CHECK(mm.theme == *night && !mm.hover_theme && !mm.theme_browse.typing && !app.node_rect(part(Grid::kSearch)).has_value());
                // open again (not within the moment after it closed): the pointer on a row tries it on, off the list the one in use is back
                mm.theme_browse.closed = {};
                app.send(Click{mayag::Clicked{.node = part(Grid::kDropdown)}});
                app.send(Typed{"glass"});
                app.tick();
                CHECK(app.node_rect(tile(*glass)).has_value());
                app.send(Enter{tile(*glass)});
                CHECK(mm.hover_theme == glass && eemacs::app::current_theme(mm).name == "eemacs-glass" && mm.theme == *night);
                app.send(Enter{part(Grid::kGround)});
                CHECK(mm.hover_theme == glass);
                app.send(Enter{encode(t_::PageTab{win, 1})});
                CHECK(!mm.hover_theme && eemacs::app::current_theme(mm).name == "3024-night");
                // Escape: what was typed goes first, then the list; Dark / Light leave only those; the wheel moves the list
                app.send(KeyMsg{key(mayag::Key::escape)});
                CHECK(mm.theme_browse.typing && mm.theme_browse.query.empty());
                app.send(Click{mayag::Clicked{.node = part(Grid::kLight)}});
                app.tick();
                CHECK(mm.theme_browse.mode == 2);
                const int before = mm.theme_browse.offset;
                app.send(Wheel{mayag::Scrolled{.node = part(Grid::kGround), .delta = {0, -1}}});
                CHECK(mm.theme_browse.offset > before);
                app.send(KeyMsg{key(mayag::Key::escape)});
                app.tick();
                CHECK(!mm.theme_browse.typing && !app.node_rect(part(Grid::kSearch)).has_value());
                app.click(tile(*dracula));   // a click on a tile keeps that one
                CHECK(mm.theme == *dracula && audit_clean(app.tree()));
            }
        }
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
            // by a real pointer: the menu stays where it opened while the pointer goes to an
            // item (it once followed the pointer, and nothing in it could be clicked)
            const auto row = app.node_rect(encode(t_::SidebarRow{static_cast<std::uint16_t>(readme)}));
            CHECK(row.has_value());
            const mayag::Vec2 on_row{row->origin.x + 40, row->origin.y + 8};
            app.window().move_to(on_row);
            app.tick();
            app.window().click(on_row, mayag::MouseButton::right, 1);
            app.tick();
            const auto item = app.node_rect(encode(t_::MenuItem{eemacs::gui::kTreeMenu, 4}));
            CHECK(item.has_value());
            const mayag::Vec2 on_item{item->origin.x + 20, item->origin.y + 8};
            app.window().move_to(on_item);
            app.tick();
            const auto still = app.node_rect(encode(t_::MenuItem{eemacs::gui::kTreeMenu, 4}));
            CHECK(still && still->origin.x == item->origin.x && still->origin.y == item->origin.y);
            app.window().click(on_item, mayag::MouseButton::left, 1);
            app.tick();
            CHECK(std::holds_alternative<overlay::None>(app.model().overlay));
            CHECK(app.window().get_clipboard() == "~/projects/eemacs/README.md");
            // the menu bar: moving to the next title opens it, clicking there keeps it open, and once more closes it
            const auto title = [&](std::uint8_t i) {
                const auto r = app.node_rect(encode(t_::MenuTitle{eemacs::gui::MenuId{i}}));
                return r ? mayag::Vec2{r->origin.x + 8, r->origin.y + 6} : mayag::Vec2{};
            };
            const auto press = [&](std::uint8_t i) {
                app.window().move_to(title(i)), app.tick();
                app.window().click(title(i), mayag::MouseButton::left, 1), app.tick();
            };
            press(0);
            CHECK(app.model().open_menu == eemacs::gui::MenuId{0});
            press(1);
            CHECK(app.model().open_menu == eemacs::gui::MenuId{1});
            press(1);
            CHECK(!app.model().open_menu);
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
        app.click(encode(t_::MenuItem{eemacs::gui::MenuId{5}, 4}));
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
            CHECK(card && card->problems.empty() && card->title &&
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
            CHECK(card && card->problems.size() == 1 && card->problems[0].kind == eemacs::gui::Tooltip::Kind::warning &&
                  card->problems[0].text.find("offset") != std::string::npos);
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
        CHECK(audit_clean(app.tree()));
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
        // a click in its line starts it again; Esc clears it, and so does the panel's search button
        app.click(encode(t_::SidebarFilter{1}));
        CHECK(app.model().tree_filter->typing);
        app.send(KeyMsg{key(mayag::Key::escape)});
        CHECK(!app.model().tree_filter);
        app.click(encode(t_::SidebarFilter{}));
        CHECK(app.model().tree_filter && app.model().tree_filter->typing);
        app.click(encode(t_::SidebarFilter{}));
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
        const auto gut = app.node_rect(encode(t_::Gutter{eemacs::gui::WindowId{1}}));
        CHECK(gut.has_value());
        const float bar_x = gut ? gut->origin.x + 5 : ta->origin.x - 6;
        app.send(Moved{{bar_x, ta->origin.y + y}});   // line 18: modified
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
        app.send(Moved{{bar_x, ta->origin.y + (w ? w->vp.pos.y_of(1, l.line_h) : l.line_h) + 0.5f * l.line_h}});
        CHECK(!app.model().hover_pending);
        // nor on a changed line's number: the card is the bar's
        app.send(Moved{{ta->origin.x - 6, ta->origin.y + y}});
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
        CHECK(audit_clean(app.tree()));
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
        CHECK(audit_clean(app.tree()));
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
        CHECK(audit_clean(app.tree()));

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
        // with Shift held the same turn goes sideways: the lines stay, and Lisp is told of no scroll; the next plain turn scrolls again
        {
            const auto told = fake.posted.size();
            app.send(SideWheel{});
            app.send(Wheel{mayag::Scrolled{.node = ta, .local = {100, 100}, .delta = {0, -60}}});
            CHECK(fake.posted.size() == told && !app.model().side_wheel);
            app.send(Wheel{mayag::Scrolled{.node = ta, .local = {100, 100}, .delta = {0, 60}}});
            CHECK(fake.posted.size() == told + 1 && fake.posted.back().starts_with("(eemacs-scroll-to 1 "));
        }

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
        {   // under the frame in Emacs Mode; a beginner's question floats
            auto& mm = const_cast<Model&>(app.model());
            const auto was = std::exchange(mm.profile, Profile::emacs);
            const auto e = eemacs::app::engine_echo(mm);
            const auto* p = std::get_if<eemacs::gui::echo::Prompt>(&e);
            CHECK(p && p->minibuffer.prompt == "Find file: " && p->minibuffer.input == "/tmp/he");
            mm.profile = Profile::beginner;
            const auto q = eemacs::app::engine_palette(mm);
            CHECK(q && q->title == "Open file" && q->input == "/tmp/he" && q->list.candidates.empty());
            CHECK(std::holds_alternative<eemacs::gui::echo::Idle>(eemacs::app::engine_echo(mm)));
            mm.profile = was;
        }
        app.tick();
        CHECK(audit_clean(app.tree()));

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
        CHECK(audit_clean(app.tree()));
        mm.profile = Profile::beginner;
        const auto pal = eemacs::app::engine_palette(app.model());
        CHECK(pal && pal->list.candidates.size() == 2 && pal->list.candidates[0].text != "find-file");
        CHECK(pal && pal->list.candidates[0].keys && pal->list.candidates[0].keys->find("C-") == std::string::npos);
        CHECK(pal && pal->list.candidates[1].text == "Fill paragraph");
        CHECK(std::holds_alternative<eemacs::gui::echo::Idle>(eemacs::app::engine_echo(app.model())));
        app.tick();
        CHECK(audit_clean(app.tree()));
        // a click on a candidate chooses it; a double click's second does nothing more
        app.send(Click{mayag::Clicked{.node = encode(t_::Candidate{1}), .count = 1}});
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-complete-accept 1)");
        app.send(Click{mayag::Clicked{.node = encode(t_::Candidate{1}), .count = 2}});
        CHECK(std::ranges::count(fake.posted, "(eemacs-complete-accept 1)") == 1);

        // the menu bar's search box and editing commands run in Lisp; so does a
        // theme (a deftheme Lisp loads; the frame draws Lisp's faces)
        app.send(Click{mayag::Clicked{.node = encode(t_::CommandSearch{})}});
        CHECK(!fake.posted.empty() && fake.posted.back().find("'execute-extended-command") != std::string::npos);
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

        // the find bar: over the text, and its fields and buttons take the pointer
        // (a real press at their place, not a message with their name on it)
        s = std::make_shared<eemacs::core::Snapshot>(*fake.snap);
        s->find = eemacs::core::Snapshot::Find{.query = "main", .current = 1, .total = 3, .replace = std::string("start")};
        fake.snap = s;
        mm.profile = Profile::beginner;
        app.send(EngineFrame{});
        app.tick(); app.tick();
        CHECK(audit_clean(app.tree()));
        const auto press_on = [&](std::uint8_t step) {
            const auto r = app.node_rect(encode(t_::FindStep{step}));
            CHECK(r.has_value());
            if (!r) return;
            const mayag::Vec2 at{r->origin.x + r->size.x / 2, r->origin.y + r->size.y / 2};
            app.window().press(at);
            app.tick();
            app.window().release(at);
            app.tick();
        };
        press_on(11);   // the field that replaces
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-find-focus t)");
        press_on(5);    // Replace All
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-find-replace-all)");
        press_on(12);   // the arrow: only find
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-find-toggle-replace)");
        press_on(6);    // match case
        CHECK(!fake.posted.empty() && fake.posted.back() == "(eemacs-find-option 'case)");
        s = std::make_shared<eemacs::core::Snapshot>(*fake.snap);
        s->find.reset();
        fake.snap = s;
        mm.profile = Profile::emacs;
        app.send(EngineFrame{});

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
        CHECK(audit_clean(app.tree()));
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
        for (int i = 0; i < 4; ++i) redraw(app);   // widths measured last frame settle
        const auto& l = app.model().look;
        CHECK(l.ui > l0.ui && l.code > l0.code && l.line_h > l0.line_h && l.menu_h > l0.menu_h);
        CHECK(l.radius < l0.radius && l.caret == eemacs::gui::Look::Caret::bar && l.sidebar_w > panel0);
        // the cursor fades unless Settings says it blinks on and off
        CHECK(l.blink_smooth);
        eemacs::app::change_setting(mm, S::cursor_blink, 1);
        redraw(app);
        CHECK(!app.model().look.blink_smooth);
        eemacs::app::change_setting(mm, S::cursor_blink, 2);
        redraw(app);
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
        CHECK(audit_clean(app.tree()));
        // shadows and animations off: the theme is flat and still
        eemacs::app::change_setting(mm, S::shadows, 0);
        eemacs::app::change_setting(mm, S::animations, 0);
        CHECK(eemacs::app::App::theme(app.model()).depth_scale == 0.0f && eemacs::app::App::theme(app.model()).motion_scale == 0.0f);
        // all of it is written to custom.el as Emacs variables, and read back
        eemacs::app::change_setting(mm, S::cursor_blink, 1);
        const auto snap = eemacs::app::settings_snapshot(app.model());
        CHECK(snap.get("eemacs-cursor-blink") == "t");
        CHECK(snap.get("eemacs-ui-font-size") == "16" && snap.get("line-spacing") == "0.5");
        CHECK(snap.get("menu-bar-mode") == "nil" && snap.get("tab-bar-show") == "t" && snap.get("cursor-type") == "'bar");
        CHECK(snap.get("fill-column") == "120" && snap.get("eldoc-idle-delay") == "nil" && snap.get("eemacs-shadows") == "nil");
        eemacs::app::Model fresh = eemacs::app::initial_model();
        CHECK(eemacs::app::restore_settings(fresh, snap));
        CHECK(fresh.prefs.ui_font_size == 3 && fresh.prefs.code_font_size == 4 && fresh.prefs.corners == 0 &&
              !fresh.prefs.menu_bar && fresh.prefs.status_bar == 2 && fresh.prefs.panel_width == 2 && !fresh.prefs.shadows &&
              fresh.prefs.cursor_blink == 1);
    });
    // init.el's numbers snap to the nearest option
    CHECK(eemacs::core::setting_parse(S::fill_width, "90") == 1 && eemacs::core::setting_parse(S::code_font_size, "15").has_value());
}

/// An engine that counts what it is handed, as the real one does.
struct CountingEngine final : eemacs::core::EngineLink {
    std::shared_ptr<const eemacs::core::Snapshot> snap = std::make_shared<eemacs::core::Snapshot>();
    std::uint64_t n = 0, keyed = 0;
    std::string typed;
    int keys = 0;
    void send(const eemacs::core::Key&) override { ++keys; keyed = ++n; }
    void type(std::string_view s) override { typed += s; keyed = ++n; }
    [[nodiscard]] std::uint64_t keys_sent() const override { return keyed; }
    [[nodiscard]] std::uint64_t sent() const override { return n; }
    std::shared_ptr<const eemacs::core::Snapshot> snapshot() const override { return snap; }
    void resize(int, int, int, int) override {}
    void set_on_publish(std::function<void()>) override {}
    void post(std::string) override { ++n; }
};

/// A letter typed into a file is drawn in the frame its key comes in, before
/// Lisp has run it; Lisp's frame takes its place.
void test_keys_ahead() {
    std::printf("keys ahead: a letter is drawn before Lisp answers, where Lisp said it only types\n");
    using eemacs::core::SyntaxSpan;
    using eemacs::core::Syntax;
    CountingEngine eng;
    std::vector<SyntaxSpan> own;   // the colours of line 1, if not the usual ones
    const auto frame = [&](std::string text, Pos point, std::uint64_t seq, std::string plain) {
        auto s = std::make_shared<eemacs::core::Snapshot>();
        s->selected = 1;
        s->seq = seq;
        s->layout = {.kind = eemacs::core::Layout::Kind::window, .window = 1};
        auto b = buffer_of(7, "hello.c", std::move(text));
        // coloured by Lisp: `return' a keyword, the note at the line's end a comment
        b.doc = b.doc.with_external_syntax();
        std::vector<std::vector<SyntaxSpan>> runs;
        const std::string line(b.doc.line(1));
        runs.push_back({SyntaxSpan{2, 8, Syntax::keyword, 0}});
        if (const auto c = line.find("//"); c != std::string::npos)
            runs.back().push_back(SyntaxSpan{static_cast<std::uint32_t>(c), static_cast<std::uint32_t>(line.size()), Syntax::comment, 0});
        if (!own.empty()) runs.back() = own;
        b.doc = b.doc.with_syntax(1, std::move(runs));
        const auto semi = static_cast<int>(line.find(';'));
        b.diagnostics.push_back({.beg = {1, semi}, .end = {1, semi + 1}, .message = "expected expression"});
        std::vector<eemacs::core::DisplayEdit> hint{{.beg = {1, semi}, .end = {1, semi}, .text = ": int"}};
        eemacs::core::WindowView v{.id = 1, .buffer = 7, .point = {point.line, point.col}};
        v.display = eemacs::core::DisplayMap::build(hint, b.doc);
        s->buffers.push_back(std::move(b));
        s->windows.push_back(std::move(v));
        s->plain_chars = std::move(plain);
        s->plain_erase = true;
        eng.snap = s;
    };
    const std::string plain_keys = "abxy_0 .";
    frame("int main() {\n  return 0;  // done\n}\n", {1, 8}, 0, plain_keys);
    eemacs::app::g_engine = &eng;
    with_app([&](auto& app) {
        const auto win = [&] { return eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1}); };
        const auto line = [&] { return std::string(win()->vp.text->line(1)); };
        // Lisp's frame once it has run everything it was handed
        const auto lisp = [&](std::string text, Pos point, std::string plain) {
            for (int i = 0; i < 4; ++i) {
                const auto n = eng.n;
                frame(text, point, n, plain);
                app.send(EngineFrame{});
                if (eng.n == n) break;   // (the frame asked nothing more of it)
            }
        };
        const std::string was = "int main() {\n  return 0;  // done\n}\n";
        lisp(was, {1, 8}, plain_keys);
        CHECK(win() && line() == "  return 0;  // done" && app.model().snapshot->seq == eng.n);

        // a letter at the end of a word: in the text at once, the cursor after it, the word's colour over it,
        // and what stands after it on the line (a hint, a problem's underline) moved along
        const auto before = eng.n;
        app.send(Typed{"x"});
        CHECK(eng.typed == "x");   // Lisp gets it all the same
        CHECK(line() == "  returnx 0;  // done" && win()->vp.point == (Pos{1, 9}));
        CHECK(app.model().ahead.size() == 1 && win()->buffer.modified);
        {
            const auto runs = win()->vp.text->syntax(1);
            CHECK(runs.size() == 2 && runs[0].beg == 2 && runs[0].end == 9 && runs[1].beg == 14 && runs[1].end == 21);
            CHECK(win()->vp.diagnostics.size() == 1 && win()->vp.diagnostics[0].range.beg == (Pos{1, 11}) &&
                  win()->vp.diagnostics[0].range.end == (Pos{1, 12}));
            const auto shown = win()->vp.display->edits(1);
            CHECK(shown.size() == 1 && shown[0].beg == 11 && shown[0].text == ": int");
        }
        // ... and the next, though Lisp has answered neither
        app.send(Typed{"y"});
        CHECK(line() == "  returnxy 0;  // done" && app.model().ahead.size() == 2 && eng.n == before + 2);

        // a frame from before them (a timer's): they stay drawn
        frame(was, {1, 8}, before, plain_keys);
        app.send(EngineFrame{});
        CHECK(line() == "  returnxy 0;  // done" && win()->vp.point == (Pos{1, 10}) && app.model().ahead.size() == 2);
        // Lisp has run the first: the second is drawn over its frame
        frame("int main() {\n  returnx 0;  // done\n}\n", {1, 9}, before + 1, plain_keys);
        app.send(EngineFrame{});
        CHECK(line() == "  returnxy 0;  // done" && app.model().ahead.size() == 1);
        // and the second: the frame is Lisp's, nothing is owed
        lisp("int main() {\n  returnxy 0;  // done\n}\n", {1, 10}, plain_keys);
        CHECK(line() == "  returnxy 0;  // done" && app.model().ahead.empty());

        // Backspace takes a letter out the same way; a space it leaves to Lisp (it may be a level of indentation)
        app.send(KeyMsg{key(mayag::Key::backspace)});
        CHECK(eng.keys == 1 && line() == "  returnx 0;  // done" && win()->vp.point == (Pos{1, 9}) && app.model().ahead.size() == 1);
        CHECK(win()->vp.text->syntax(1).size() == 2 && win()->vp.text->syntax(1)[0].end == 8 && win()->vp.text->syntax(1)[1].beg == 14);
        lisp("int main() {\n  returnx 0;  // done\n}\n", {1, 2}, plain_keys);
        app.send(KeyMsg{key(mayag::Key::backspace)});
        CHECK(eng.keys == 2 && line() == "  returnx 0;  // done" && app.model().ahead.empty());

        // a key Lisp has more to do for (a bracket: its pair closes) waits for Lisp, and so does what is typed after it
        lisp("int main() {\n  returnx 0;  // done\n}\n", {1, 9}, plain_keys);
        app.send(Typed{"("});
        CHECK(line() == "  returnx 0;  // done" && app.model().ahead.empty());
        app.send(Typed{"a"});
        CHECK(line() == "  returnx 0;  // done" && app.model().ahead.empty());
        lisp("int main() {\n  returnx(a) 0;  // done\n}\n", {1, 11}, plain_keys);
        CHECK(line() == "  returnx(a) 0;  // done");

        // a parser that reads the line another way with each key: a word behind the cursor has one change,
        // and holds still after it until the typing pauses
        {
            const auto colour = [&](std::size_t byte) {
                for (const auto& r : win()->vp.text->syntax(1)) if (r.beg <= byte && byte < r.end) return r.syntax;
                return Syntax::text;
            };
            const auto typed = [&](const std::string& code, Syntax std_is) {
                own = {SyntaxSpan{2, 5, std_is, 0}};
                app.send(Typed{"("});   // (left to Lisp: only its frames are looked at)
                lisp("int main() {\n  " + code + "\n}\n", {1, 2 + static_cast<int>(code.size())}, plain_keys);
            };
            own = {SyntaxSpan{2, 5, Syntax::type, 0}};
            lisp("int main() {\n  \n}\n", {1, 2}, plain_keys);
            typed("std", Syntax::type);
            typed("std:", Syntax::type);
            typed("std::", Syntax::keyword);
            CHECK(colour(3) == Syntax::keyword && !app.model().calm.held);
            typed("std::v", Syntax::type);
            CHECK(colour(3) == Syntax::keyword && app.model().calm.held);
            typed("std::ve", Syntax::keyword);
            CHECK(colour(3) == Syntax::keyword && !app.model().calm.held);
            typed("std::vec", Syntax::type);
            CHECK(colour(3) == Syntax::keyword);
            app.send(eemacs::app::ColoursSettle{});
            CHECK(colour(3) == Syntax::type && !app.model().calm.held);
            own.clear();
        }

        // a file the lexer colours, with a language server's colours over it: a key drawn ahead keeps those
        {
            auto snap = std::make_shared<eemacs::core::Snapshot>(*eng.snap);
            snap->seq = eng.n;
            auto& b = snap->buffers.front();
            b = buffer_of(7, "a.kt", "fun f() {\n  names = 1\n}\n");
            b.doc = b.doc.with_syntax_over(1, {{SyntaxSpan{2, 7, Syntax::text, 3}}});
            auto& v = snap->windows.front();
            v.point = {1, 11}, v.display = {};
            snap->plain_chars = "abxy_0 .";
            eng.snap = snap;
            app.send(EngineFrame{});
            for (int i = 0; i < 3 && app.model().snapshot->seq != eng.n; ++i) {   // (what the frame asked of it is done)
                auto next = std::make_shared<eemacs::core::Snapshot>(*snap);
                next->seq = eng.n;
                eng.snap = next;
                app.send(EngineFrame{});
            }
            const auto face = [&](std::size_t byte) {
                for (const auto& r : win()->vp.text->syntax(1)) if (r.beg <= byte && byte < r.end) return static_cast<int>(r.face);
                return 0;
            };
            CHECK(face(3) == 3);
            app.send(Typed{"0"});
            CHECK(line() == "  names = 10" && app.model().ahead.size() == 1 && face(3) == 3 && face(10) == 0);
        }

        // at the end of a comment that runs to the end of the line, anything typed is more of it
        lisp(was, {1, 20}, plain_keys);
        app.send(Typed{"."});
        CHECK(line() == "  return 0;  // done." && win()->vp.text->syntax(1).back().end == 21);

        // a name keeps the colour it has: that the same letters were plain once (before the language server
        // was up) takes nothing away, or the word would blink with every letter
        const auto type_x = [&](Syntax had, std::optional<Syntax> then) {
            own = {{2, 7, had, 0}};
            lisp("int main() {\n  color 0;  // done\n}\n", {1, 7}, plain_keys);
            app.send(Typed{"x"});
            const auto runs = win()->vp.text->syntax(1);
            const auto shown = runs.empty() || runs[0].beg != 2 ? Syntax::text : runs[0].syntax;
            own = {{14, 21, Syntax::comment, 0}};
            if (then) own.insert(own.begin(), {2, 8, *then, 0});
            lisp("int main() {\n  colorx 0;  // done\n}\n", {1, 8}, plain_keys);
            return shown;
        };
        (void)type_x(Syntax::keyword, std::nullopt);   // (seen plain: `colorx' is no keyword)
        CHECK(type_x(Syntax::keyword, std::nullopt) == Syntax::text);
        CHECK(type_x(Syntax::property, std::nullopt) == Syntax::property);
        CHECK(type_x(Syntax::type, std::nullopt) == Syntax::type);
        (void)type_x(Syntax::property, Syntax::keyword);   // (and now it is one)
        CHECK(type_x(Syntax::property, Syntax::keyword) == Syntax::keyword);
        own.clear();

        // nothing is drawn ahead where Lisp names no plain key: a prompt is up, a chord waits, the file is read-only
        lisp(was, {1, 8}, "");
        app.send(Typed{"x"});
        CHECK(line() == "  return 0;  // done" && app.model().ahead.empty());
        // ... nor after something else went to Lisp that it has not answered (a click moves the cursor)
        lisp(was, {1, 8}, plain_keys);
        eng.post("(goto-char 1)");
        app.send(Typed{"x"});
        CHECK(line() == "  return 0;  // done" && app.model().ahead.empty());
        CHECK(audit_clean(app.tree()));
    });
    eemacs::app::g_engine = nullptr;
}

/// The terminal panel's own shells (shell.hpp): a real program on a pty, its
/// output in the grid, keys and a paste in, a resize, its end noticed.
void test_terminal() {
    namespace sh = eemacs::app::shell;
    if (!sh::available()) return;
    const std::string name = "*Terminal test*";
    const auto screen = [&] {
        std::string all;
        if (const auto* g = sh::grid(name))
            for (const auto& line : g->lines) {
                for (const auto& cell : line.cells) all += cell.text;
                all += '\n';
            }
        return all;
    };
    // wait for `what` to show, for at most a few seconds of the program's time
    const auto shows = [&](std::string_view what) {
        for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(8); std::chrono::steady_clock::now() < until;) {
            (void)sh::settle();
            if (screen().find(what) != std::string::npos) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    };
    CHECK(sh::start({.name = name, .cwd = "/", .program = "/bin/sh", .scrollback = 100}));
    CHECK(sh::has(name));
    sh::want_size(name, 60, 12);
    (void)sh::settle();
    sh::text(name, "echo he");
    sh::text(name, "llo-$((40+2))");
    CHECK(sh::key(name, *eemacs::core::make_key(eemacs::core::NamedKey::ret, 0, {})));
    CHECK(shows("hello-42"));
    {
        const auto* g = sh::grid(name);
        CHECK(g && g->cols == 60 && g->rows == 12);
    }
    sh::text(name, "stty size\r");
    CHECK(shows("12 60"));   // the program was told the size too
    // a paste is typed in, not run (the shell asked for pastes in brackets): Return runs it
    sh::paste(name, "printf '\\033[31mred\\033[0m-%s\\n' done");
    CHECK(shows("' done"));
    CHECK(sh::key(name, *eemacs::core::make_key(eemacs::core::NamedKey::ret, 0, {})));
    CHECK(shows("red-done"));
    {   // the red cells carry a colour of their own
        bool red = false;
        if (const auto* g = sh::grid(name))
            for (const auto& line : g->lines)
                for (std::size_t i = 0; i + 2 < line.cells.size(); ++i)
                    red = red || (line.cells[i].text == "r" && line.cells[i + 1].text == "e" && line.cells[i + 2].text == "d" && !line.cells[i].default_fg);
        CHECK(red);
    }
    // find, and a word under the pointer
    CHECK(sh::find(name, "hello", false).total >= 2);
    sh::find_end(name);
    // more lines than the screen: they scroll away and come back
    sh::text(name, "seq 1 40\r");
    CHECK(shows("\n40"));
    CHECK(sh::depth(name).history > 0);
    sh::scroll_to(name, true);
    CHECK(sh::depth(name).offset > 0);
    sh::select_all(name);
    CHECK(sh::selection(name).find("hello-42") != std::string::npos);
    sh::scroll_to(name, false);
    sh::text(name, "exit\r");
    bool ended = false;
    for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(8); !ended && std::chrono::steady_clock::now() < until;) {
        for (const auto& n : sh::settle().ended) ended = ended || n == name;
        if (!ended) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(ended);
    sh::end(name);
    CHECK(!sh::has(name));
}

/// Sticky scroll: which lines pin at the top of code, from its indentation.
void test_sticky_lines() {
    const std::string src =
        "#include <x>\n"                 // 0
        "class Canvas {\n"               // 1
        "public:\n"                      // 2
        "    void paint(int p,\n"        // 3
        "               int c)\n"        // 4
        "    {\n"                        // 5
        "        if (p < 0) {\n"         // 6
        "            // nothing\n"       // 7
        "#if DEBUG\n"                    // 8
        "            log(p);\n"          // 9
        "#endif\n"                       // 10
        "\n"                             // 11
        "            return;\n"          // 12
        "        }\n"                    // 13
        "        draw(p, c);\n"          // 14
        "    }\n"                        // 15
        "};\n";                          // 16
    const auto t = Text::make(src, Lang::cpp);
    using V = std::vector<int>;
    using eemacs::gui::StickyLines;
    // what a line is nested in: a brace on its own line names the line it
    // follows (past a long signature), `public:` is the class's, and a
    // preprocessor line at the margin opens nothing
    CHECK(StickyLines::scopes(*t, 9, 4) == (V{1, 3, 6}));
    CHECK(StickyLines::scopes(*t, 12, 4) == (V{1, 3, 6}));
    CHECK(StickyLines::scopes(*t, 11, 4) == (V{1, 3, 6}));   // a blank line: as deep as the code after it
    CHECK(StickyLines::scopes(*t, 8, 4) == (V{1, 3, 6}));    // `#if`: likewise
    CHECK(StickyLines::scopes(*t, 14, 4) == (V{1, 3}));
    CHECK(StickyLines::scopes(*t, 4, 4) == (V{1, 3}));       // a signature's second line is under its first
    CHECK(StickyLines::scopes(*t, 1, 4).empty() && StickyLines::scopes(*t, 0, 4).empty());
    // a line pins once it has scrolled under the rows pinned before it
    CHECK(StickyLines::of(*t, 1, 4, 5).empty());             // `class Canvas {` is still the first row
    CHECK(StickyLines::of(*t, 3, 4, 5) == (V{1}));
    CHECK(StickyLines::of(*t, 6, 4, 5) == (V{1, 3, 6}));     // the `if` is under the rows before it: it pins too
    CHECK(StickyLines::of(*t, 9, 4, 5) == (V{1, 3, 6}));
    CHECK(StickyLines::of(*t, 9, 4, 1) == (V{1}));           // never more than asked for
    CHECK(StickyLines::of(*t, 13, 4, 5) == (V{1}));          // the function ends under the rows: its line lets go
    CHECK(StickyLines::of(*t, 16, 4, 5).empty());
    // drawn: a band over the text, each row a button to its line
    with_app([&](auto& app) {
        auto& m = const_cast<eemacs::app::Model&>(app.model());
        m.overlay = eemacs::app::overlay::None{};
        eemacs::gui::Window* w = eemacs::gui::find_window(m.tree, eemacs::gui::WindowId{1});
        CHECK(w != nullptr);
        if (!w) return;
        m.selected = w->id;
        w->vp.text = t;
        w->vp.pos.to(9, t->line_count());
        w->vp.point = {14, 0};
        w->display.sticky = true;
        const auto pinned = [&](int line) {
            return app.node_rect(encode(t_::StickyLine{w->id, static_cast<std::uint32_t>(line)})).has_value();
        };
        redraw(app); redraw(app);
        CHECK(audit_clean(app.tree()));
        CHECK(pinned(1) && pinned(3) && pinned(6));
        w->vp.point = {10, 0};   // the cursor's line is never under a pinned row
        app.send(Moved{{6, 6}});
        app.tick(); app.tick();
        CHECK(pinned(1) && !pinned(3));
        w->vp.point = {14, 0};
        m.look_opts[eemacs::core::Setting::sticky_scroll] = 0;   // Settings › Editor › Sticky scroll: off
        app.send(Moved{{6, 6}});
        app.tick(); app.tick();
        CHECK(!pinned(1));
    });
}

/// The minimap: the file in miniature, a press in it moves the view there.
void test_minimap() {
    std::printf("minimap: the whole file beside the text, a press goes there\n");
    using eemacs::gui::Minimap;
    // a file shorter than the map starts at its top; a longer one moves through it
    CHECK(Minimap::first_line(100, 40, 30, 600) == 0);
    CHECK(Minimap::first_line(10000, 0, 30, 600) == 0);
    CHECK(std::abs(Minimap::first_line(10000, 9970, 30, 600) - (10000 - 200)) < 1e-6);
    // where a press puts the view: its middle under the pointer, within the file
    CHECK(Minimap::top_for(0, 100, 30, 600) == 0);
    CHECK(std::abs(Minimap::top_for(150, 100, 30, 600) - 35) < 1e-6);   // row 50 in the middle
    CHECK(Minimap::top_for(600, 100, 30, 600) == 70);
    CHECK(Minimap::top_for(0, 10000, 30, 600) == 0 && Minimap::top_for(600, 10000, 30, 600) == 9970);
    for (const float y : {60.0f, 200.0f, 333.0f, 540.0f}) {   // and the slider is then under the pointer
        const double top = Minimap::top_for(y, 10000, 30, 600);
        const double mid = (top + 15 - Minimap::first_line(10000, top, 30, 600)) * Minimap::kRow;
        CHECK(std::abs(mid - y) < 1.0);
    }
    with_app([](auto& app) {
        auto& m = const_cast<eemacs::app::Model&>(app.model());
        m.overlay = eemacs::app::overlay::None{};
        eemacs::gui::Window* w = eemacs::gui::find_window(m.tree, eemacs::gui::WindowId{1});
        CHECK(w != nullptr);
        if (!w) return;
        std::string src;
        for (int i = 0; i < 3000; ++i) src += i % 5 ? "    const auto value = compute(i) + 1;  // note\n" : "int f(int i) {\n";
        w->vp.text = Text::make(src, Lang::cpp);
        w->display.sticky = true;
        const auto map = encode(t_::Minimap{w->id});
        app.tick(); app.tick();
        CHECK(!app.node_rect(map));   // off until asked for
        m.look_opts[eemacs::core::Setting::minimap] = 1;
        app.send(Moved{{6, 6}});   // (the model was changed behind the program's back: any message has it drawn again)
        app.tick(); app.tick();
        const auto r = app.node_rect(map);
        const auto ta = app.node_rect(encode(t_::TextArea{w->id}));
        CHECK(r && ta && r->origin.x >= ta->origin.x + ta->size.x - 0.5f && std::abs(r->size.x - Minimap::kWidth) < 0.01f);
        CHECK(audit_clean(app.tree()));
        if (!r) return;
        // a press two thirds down: the view is two thirds through the file
        app.window().press({r->origin.x + 30, r->origin.y + r->size.y * 2 / 3});
        app.tick();
        app.window().release({r->origin.x + 30, r->origin.y + r->size.y * 2 / 3});
        app.tick();
        CHECK(w->vp.pos.top > 1800 && w->vp.pos.top < 2200);
        // a search's matches and what is selected are marked on it, inside its strip
        w->vp.decorations = eemacs::core::search_matches(w->vp.text->line_count(), [&](int i) { return w->vp.text->line(i); }, "compute", 3);
        w->vp.mark = Pos{w->vp.pos.top + 2, 0};
        w->vp.point = Pos{w->vp.pos.top + 9, 4};
        app.send(Moved{{8, 8}});
        app.tick(); app.tick();
        CHECK(audit_clean(app.tree()));
        const auto r2 = app.node_rect(map);
        CHECK(r2 && std::abs(r2->size.x - Minimap::kWidth) < 0.01f);
    }, {1600, 900});
}

/// Prose: Markdown as nodes, for a document's page and a hover card.
void test_prose() {
    std::printf("prose: documentation is drawn as a document\n");
    const std::string doc = "### function `area`\n\n---\n\u2192 `float`\n\nThe area of the *shape*, in **square** cells.\n\n"
                            "- one\n- two\n\n```cpp\n// In Shape\npublic: float area() const\n```\n";
    with_app([&](auto& app) {
        const auto& c = mayag::ctx();
        const auto& l = app.model().look;
        // a card is as wide as what it says, and no wider than it may be
        const float w = eemacs::gui::Prose::natural_width(c, l, doc, 536);
        CHECK(w > 120 && w < 536);
        CHECK(eemacs::gui::Prose::natural_width(c, l, std::string(400, 'x'), 300) == 300);
        const mayag::Node n = eemacs::gui::Prose{.look = l, .source = doc, .column = w, .compact = true}.view(c);
        // every block is there: the heading, the rule, both paragraphs, both items, the code
        std::string all;
        const auto walk = [&](const auto& self, const mayag::Node& x) -> void {
            if (x.kind() == mayag::NodeKind::text) all += std::string(x.text()) + "|";
            for (const auto& ch : x.children()) self(self, ch);
        };
        walk(walk, n);
        CHECK(all.find("function ") != std::string::npos && all.find("area|") != std::string::npos);
        CHECK(all.find("square|") != std::string::npos && all.find("two|") != std::string::npos);
        CHECK(all.find("public") != std::string::npos && all.find("```") == std::string::npos && all.find("**") == std::string::npos);
        // a page: an alert says what it is, what is under an item and in a quote is drawn there, names and
        // character references are meant, a picture's words stand for it, a footnote is at the end
        const std::string page = "> [!WARNING]\n> Mind the *gap*\n>\n> - in it\n> > deeper\n\n1. first\n\n   under it\n\n   ```c\n   int x;\n   ```\n\n"
                                 "| l | c | r |\n|:--|:-:|--:|\n| 1 | 2 | 3 |\n\nAT&amp;T [docs][d] ![logo](l.png)[^n] <kbd>Esc</kbd>\n\n[d]: http://d.x\n[^n]: the note\n";
        const mayag::Node pn = eemacs::gui::Prose{.look = l, .source = page, .column = 600}.view(c);
        all.clear();
        walk(walk, pn);
        CHECK(all.find("Warning|") != std::string::npos && all.find("[!") == std::string::npos && all.find("gap") != std::string::npos);
        CHECK(all.find("deeper|") != std::string::npos && all.find("under ") != std::string::npos && all.find("int") != std::string::npos);
        CHECK(all.find("AT&T ") != std::string::npos && all.find("docs|") != std::string::npos && all.find("logo|") != std::string::npos);
        CHECK(all.find("|1|") != std::string::npos && all.find("Esc|") != std::string::npos && all.find("[d]:") == std::string::npos &&
              all.find("the ") != std::string::npos && all.find("[^n]") == std::string::npos);
    });
}

/// DocPage: where everything on a document's page is, and what is found there.
void test_media() {
    std::printf("player: where its picture, bar and moments are\n");
    using eemacs::gui::Media;
    using eemacs::gui::MediaState;
    using eemacs::media::Now;
    using eemacs::media::Track;
    Now n;
    n.is = Now::Is::open, n.w = 1920, n.h = 1080, n.length = 100, n.paused = false, n.seekable = true;
    n.tracks.push_back({.kind = Track::Kind::film, .id = 1, .chosen = true});
    // a film is as large as the pane, a song's cover never
    CHECK((Media::fit(n, {960, 900}) == mayag::Vec2{960, 540}) && (Media::fit(n, {3840, 1080}) == mayag::Vec2{1920, 1080}));
    CHECK(Media::fit(n, {0, 0}).x == 0);
    Now song = n;
    song.tracks[0].cover = true;
    CHECK(Media::fit(song, {1400, 1000}).x <= 340 && Media::fit(song, {300, 200}).x == 0);
    // the time line is in the bar, the bar in the pane; its ends are the film's
    for (const mayag::Vec2 pane : {mayag::Vec2{260, 160}, mayag::Vec2{900, 700}, mayag::Vec2{2500, 1300}}) {
        const bool whole = pane.x > 2000;
        const auto b = Media::bar(pane, whole), l = Media::line(pane, whole);
        CHECK(b.origin.x >= 0 && b.right() <= pane.x && b.bottom() <= pane.y && l.origin.x > b.origin.x && l.right() < b.right() && l.bottom() < b.bottom());
        MediaState s;
        s.whole = whole;
        s.now = std::make_shared<const Now>(n);
        s.over = mayag::Vec2{l.origin.x + l.size.x / 2, l.origin.y + 5};
        CHECK(Media::moment(s, pane) && std::abs(*Media::moment(s, pane) - 50) < 1);
        s.over = mayag::Vec2{l.origin.x + 5, l.origin.y - 30};
        CHECK(!Media::moment(s, pane));
        // it steps aside while a film plays and the pointer rests, and only then (on the whole screen as in a pane)
        s.moved = 10;
        CHECK(Media::bar_shown(s, pane, 11) && !Media::bar_shown(s, pane, 11 + Media::kRest));
        s.over = mayag::Vec2{b.origin.x + 20, b.origin.y + 60};
        CHECK(Media::bar_shown(s, pane, 100));
        s.over.reset();
        n.paused = true, s.now = std::make_shared<const Now>(n), n.paused = false;
        CHECK(Media::bar_shown(s, pane, 100));
        s.now = std::make_shared<const Now>(song);
        CHECK(Media::bar_shown(s, pane, 100));
    }
}

void test_doc_page() {
    std::printf("document page: set for its width, and read back\n");
    using eemacs::gui::DocPage;
    namespace md = eemacs::core::markdown;
    const std::string text = "# Title\n\nSome *words* that go on for long enough to need a second line in a narrow page, and `code` too, "
                             "https://an.address/that/is/much/longer/than/any/line/of/a/narrow/page/can/be/without/being/cut/somewhere.\n\n"
                             "- one\n- [x] two\n  1. three\n\n> [!TIP]\n> do it\n\n| a | b | c |\n|---|:-:|--:|\n| 1 | `2 MB` | a longer cell with several words in it |\n\n"
                             "```py\ndef f(x):\n    return x\n```\n\n<details><summary>More</summary>\n\nhidden [link](#title)\n\n</details>\n\n\u65e5\u672c\u8a9e\u306e\u6587\u7ae0\u306f\u7a7a\u767d\u304c\u306a\u3044\u306e\u3067\u3069\u3053\u3067\u3082\u6298\u308a\u8fd4\u305b\u308b\u3002\n\nlast\n";
    with_app([&](auto& app) {
        const auto& c = mayag::ctx();
        const auto& l = app.model().look;
        const auto doc = md::parse(text);
        for (const float w : {240.0f, 400.0f, 760.0f}) {
            const std::set<int> folds{0};
            const DocPage p = DocPage::of(c, doc, {.look = l, .column = w, .document = true});
            const DocPage open = DocPage::of(c, doc, {.look = l, .column = w, .document = true, .folds = &folds});
            CHECK(p.height > 100 && open.height > p.height && open.links.size() == p.links.size() + 1);
            CHECK(!p.words.contains("hidden") && open.words.contains("hidden") && p.anchors.contains("title"));
            bool inside = true, ordered = true, same = true;
            for (const auto& r : open.runs) inside &= r.x >= -4 && r.x + r.w <= w + 12 && r.y >= -4 && r.y + r.h <= open.height + 8;
            for (const auto& b : open.boxes) inside &= b.r.left() >= -5 && b.r.right() <= w + 6;
            for (std::size_t i = 1; i < open.parts.size(); ++i) ordered &= open.parts[i].top >= open.parts[i - 1].bottom - 0.5f && open.parts[i].line >= open.parts[i - 1].line;
            CHECK(inside);
            CHECK(ordered);
            for (std::size_t i = 0; i < open.runs.size(); i += 3) {   // the pointer on a run's first letter finds it
                const auto& r = open.runs[i];
                same &= r.len == 0 || open.letter(c, {r.x + 0.5f, r.y + r.h / 2}) == r.at;
            }
            CHECK(same);
            const auto at = static_cast<std::uint32_t>(open.words.find("words"));
            const auto word = open.word(at + 2);
            CHECK(word.first == at && word.second == at + 5);
            CHECK(open.behind(c, at, at + 5, 0, open.height).size() == 1 && open.behind(c, 0, static_cast<std::uint32_t>(open.words.size()), 0, open.height).size() > 8);
            CHECK(open.y_of(0) == 0 && open.y_of(2) > 0 && open.y_of(1000) >= open.y_of(8));
            const auto& last = open.parts[open.parts.size() - 2];
            CHECK(static_cast<int>(open.line_of(last.top + 1)) == last.line && open.words.contains("1\t2 MB\ta longer"));
            CHECK(std::ranges::count_if(open.parts, [](const auto& x) { return x.check.width() > 0 && x.done; }) == 1);
            CHECK(std::ranges::count_if(open.parts, [](const auto& x) { return x.code.starts_with("def f"); }) == 1);
        }
        // a picture in a table is made smaller before the words beside it are cut
        const eemacs::gui::DocPictures pics{{"p.png", {.file = "/p.png", .handle = 1, .w = 1600, .h = 1000}}};
        const DocPage t = DocPage::of(c, md::parse("| Format | Picture |\n|---|---|\n| JPEG | ![x](p.png) |\n"), {.look = l, .column = 400, .document = true, .pictures = &pics});
        CHECK(t.pics.size() == 1 && t.pics[0].r.width() > 200 && t.pics[0].r.right() <= 400);
        CHECK(std::ranges::count_if(t.runs, [&](const auto& r) { return std::string_view(t.words).substr(r.at, r.len) == "Format"; }) == 1);
    });
}

/// Everything drawn is a widget (cmake/widgets.cmake checks the sources; this, the types).
void test_widgets() {
    std::printf("widgets: every part of the frame is one, and builds a node\n");
    using namespace eemacs::gui;
    // the parts that were drawn in passing, each now a widget of its own
    static_assert(Widget<Wash> && Widget<MatchedText> && Widget<ExtraCaret> && Widget<SidewaysBar> && Widget<InlineImage>);
    static_assert(Widget<Squiggle> && Widget<LispMark> && Widget<MinimapBars> && Widget<MatchLine> && Widget<LispLinesView>);
    static_assert(Widget<SplitView> && Widget<TreeNodeView> && Widget<ChildFrameView> && Widget<Window> && Widget<WindowTree>);
    static_assert(SizedWidget<DropZone> && Widget<DragGhost> && Widget<Divider> && Widget<Frame>);
    // ...and the ones drawn around what they are given
    static_assert(Container<Chip, mayag::Node> && Container<ListRow, std::vector<mayag::Node>> && Container<Backdrop, mayag::Node>);
    with_app([&](auto& app) {
        const auto& c = mayag::ctx();
        const auto& l = app.model().look;
        const std::vector<int> hits{0, 2};
        const eemacs::core::WindowView::Mark mark{.line = 0, .text = "!"};
        const std::vector<eemacs::core::FormatLine> lines(2);
        const std::vector<mayag::Node> built = {
            Wash{.at = {4, 5}, .size = {30, 10}, .radius = 3, .edge = Wash::Ink(face::fg_accent)}.view(c),
            MatchedText{.text = "abc", .matches = &hits}.view(c),
            ExtraCaret{.look = l, .at = {8, 0}}.view(c),
            SidewaysBar{.window = WindowId{1}, .width = 300, .top = 100, .thumb_x = 10, .thumb_w = 60}.view(c),
            InlineImage{.at = {0, 0}, .size = {20, 20}}.view(c),
            Squiggle{.at = {0, 10}, .width = 40}.view(c),
            LispMark{.look = l, .mark = &mark, .height = l.line_h}.view(c),
            MinimapBars{.data = std::make_shared<MinimapBars::Bars>()}.view(c),
            LispLinesView{.look = l, .lines = &lines}.view(c),
            DropZone{.look = l, .where = DropZone::Where::right, .size = {200, 300}}.view(c),
            DropZone{.look = l, .where = DropZone::Where::strip, .size = {3, 26}}.view(c),
            DragGhost{.look = l, .name = "main.py", .hint = "A new pane on the right"}.view(c),
        };
        CHECK(built.size() == 12);
        // the window tree is widgets all the way down: a split draws its windows, each with the frame's look
        WindowNode root{Window{.id = WindowId{1}}};
        CHECK(split_window(root, WindowId{1}, Axis::row, Window{.id = WindowId{2}}, SplitId{1}));
        const mayag::Node tree = TreeNodeView{.node = &root, .look = l}.view(c);
        CHECK(tree.find(encode(target::Pane{WindowId{1}})) && tree.find(encode(target::Pane{WindowId{2}})));
        CHECK(tree.find(encode(target::Divider{SplitId{1}, 0})) && tree.find(encode(target::Split{SplitId{1}})));
        // the status in a narrow window: whole parts go, the least needed first, never half of one
        FrameStatus fs{.window = WindowId{1}, .point = {9, 3}};
        fs.buffer.major_mode = "C++";
        fs.buffer.vc_branch = "main";
        fs.buffer.modified = true;
        fs.buffer.diagnostics.errors = 2;
        const auto has = [&](const mayag::Node& n, ModeSeg s) { return n.find(encode(target::ModeLineSeg{WindowId{1}, s})) != nullptr; };
        const mayag::Node whole = Status{.look = l, .status = fs}.view(c);
        CHECK(has(whole, ModeSeg::diagnostics) && has(whole, ModeSeg::position) && has(whole, ModeSeg::vc) &&
              has(whole, ModeSeg::major_mode) && has(whole, ModeSeg::state));
        const mayag::Node some = Status{.look = l, .status = fs, .room = 150}.view(c);
        CHECK(has(some, ModeSeg::diagnostics) && has(some, ModeSeg::position) && !has(some, ModeSeg::state) && !has(some, ModeSeg::vc));
        const mayag::Node least = Status{.look = l, .status = fs, .room = 10}.view(c);
        CHECK(has(least, ModeSeg::position) && !has(least, ModeSeg::diagnostics) && !has(least, ModeSeg::major_mode));
        // a field's cursor is the shape Settings says: only a block is on a letter, and shows it
        const auto texts = [&](Look::Caret shape, std::string text, int cursor) {
            Look fl = l;
            fl.caret = shape;
            std::string all;
            const auto walk = [&](const auto& self, const mayag::Node& x) -> void {
                if (x.kind() == mayag::NodeKind::text) all += std::string(x.text()) + "|";
                for (const auto& ch : x.children()) self(self, ch);
            };
            walk(walk, InputLine{.look = fl, .text = std::move(text), .placeholder = "Search", .cursor = cursor}.view(c));
            return all;
        };
        CHECK(texts(Look::Caret::block, "abc", 1) == "abc|b|" && texts(Look::Caret::block, "abc", -1) == "abc|");
        CHECK(texts(Look::Caret::block, "", -1) == "Search|S|");
        CHECK(texts(Look::Caret::bar, "abc", 1) == "abc|" && texts(Look::Caret::underline, "abc", 1) == "abc|");
        // ...and blinks as the one in a file: lit, dark, and steady once left alone
        Look bl = l;
        bl.blink = true;
        bl.blink_smooth = false;
        CHECK(bl.caret_glow(c, c.time - 0.2) == 1.0f && bl.caret_glow(c, c.time - 0.7) == 0.0f && bl.caret_glow(c, c.time - 20) == 1.0f);
        bl.blink = false;
        CHECK(bl.caret_glow(c, c.time - 0.7) == 1.0f);
        // a shortcut is a cap a key, two presses apart; a + can be the key itself
        using Caps = std::vector<std::vector<std::string>>;
        CHECK((KeyChord::presses("Ctrl+K, Ctrl+Shift+T") == Caps{{"Ctrl", "K"}, {"Ctrl", "Shift", "T"}}));
        CHECK((KeyChord::presses("Ctrl++") == Caps{{"Ctrl", "+"}}) && (KeyChord::presses("F9") == Caps{{"F9"}}));
        CHECK((KeyChord::presses("C-x 3") == Caps{{"C-x"}, {"3"}}) && KeyChord::presses("").empty());
        // the palette's list: its headings take room, but never the chosen row's
        Completions list{.look = l, .selected = 9, .rows = 10, .fixed_w = 600};
        for (int i = 0; i < 10; ++i) list.candidates.push_back({.text = "c", .group = i < 2 ? "Recently used" : "Commands"});
        CHECK(list.view(c).find(encode(target::Candidate{9})) != nullptr);
        list.selected = 0;
        const mayag::Node upper = list.view(c);
        CHECK(upper.find(encode(target::Candidate{0})) && !upper.find(encode(target::Candidate{9})));
    });
}

/// Dragging a tab or a file onto a pane: what a drop at each place means, and what is lit for it.
void test_drop_zones() {
    std::printf("drop zones: the edge a drop is near, the half it would take\n");
    using eemacs::gui::DropZone;
    using W = DropZone::Where;
    const mayag::Rect pane{{100, 50}, {800, 634}};   // its tab strip is the top 34
    const float tab = 34;
    CHECK(DropZone::where_at(pane, {500, 60}, tab) == W::strip && DropZone::where_at(pane, {101, 83}, tab) == W::strip);
    CHECK(DropZone::where_at(pane, {500, 380}, tab) == W::centre);
    CHECK(DropZone::where_at(pane, {120, 380}, tab) == W::left && DropZone::where_at(pane, {880, 380}, tab) == W::right);
    CHECK(DropZone::where_at(pane, {500, 100}, tab) == W::above && DropZone::where_at(pane, {500, 670}, tab) == W::below);
    // a corner goes to the nearer edge, measured as a share of the pane
    CHECK(DropZone::where_at(pane, {110, 300}, tab) == W::left && DropZone::where_at(pane, {300, 90}, tab) == W::above);
    // just inside the middle on every side
    CHECK(DropZone::where_at(pane, {100 + 800 * 0.25f, 50 + 34 + 600 * 0.25f}, tab) == W::centre);
    // what is lit: half the pane on that side, all of it for the middle, a thin mark on the strip
    const auto half = [&](W w) { return DropZone::area(pane, w, tab); };
    CHECK(half(W::left).origin.x == 100 && half(W::left).size.x == 400 && half(W::left).size.y == 634);
    CHECK(half(W::right).origin.x == 500 && half(W::right).size.x == 400);
    CHECK(half(W::above).origin.y == 50 && half(W::above).size.y == 317 && half(W::above).size.x == 800);
    CHECK(half(W::below).origin.y == 367 && half(W::below).size.y == 317);
    CHECK(half(W::centre).origin.x == 100 && half(W::centre).size.x == 800 && half(W::centre).size.y == 634);
    const mayag::Rect mark = DropZone::area(pane, W::strip, tab, 340);
    CHECK(mark.size.x == DropZone::kMark && std::abs(mark.origin.x - (340 - DropZone::kMark / 2)) < 0.01f && mark.size.y == tab - 8);
    CHECK(DropZone::area(pane, W::strip, tab, 5000).origin.x <= 900 - DropZone::kMark);   // (kept within the pane)
    // Lisp's names for the sides (split-window's)
    CHECK(DropZone::side(W::left) == "left" && DropZone::side(W::right) == "right" && DropZone::side(W::above) == "above" &&
          DropZone::side(W::below) == "below" && DropZone::side(W::centre).empty() && DropZone::side(W::strip).empty());
}

/// A table's and a PDF's places: what the pointer is on is what was drawn there.
void test_previews() {
    std::printf("previews: a table's cells and a PDF's pages are where they are drawn\n");
    using K = Table::Hit::Kind;
    Look l;
    l.theme = &themes::eemacs_mocha;
    const mayag::Vec2 pane{600, 400};
    TableState s;
    std::string text = "id,name\n";
    for (int i = 0; i < 5000; ++i) text += std::to_string(i) + ",somebody\n";
    s.view.show(eemacs::core::Document::from(text, eemacs::core::Lang::plain), "a.csv", nullptr);
    CHECK(s.view.sheet() && s.view.sheet()->rows() == 5000);
    const auto first = [&](K kind) {   // the first point of the pane that is `kind`
        for (float y = 1; y < pane.y; y += 3)
            for (float x = 1; x < pane.x; x += 3)
                if (const auto h = Table::at(s, l, pane, {x, y}); h.kind == kind) return std::optional(h);
        return std::optional<Table::Hit>();
    };
    CHECK(first(K::name) && first(K::name)->col == 0 && first(K::edge) && first(K::number) && first(K::down) && !first(K::across));
    CHECK(first(K::cell) && first(K::cell)->row == 0 && first(K::cell)->col == 0);
    for (const int row : {4999, 0, 2500}) {   // wherever the cell picked is, it comes into sight
        s.view.pick(row, 1);
        Table::reveal(s, l, pane);
        bool seen = false;
        for (float y = 1; y < pane.y; y += 3) seen |= Table::at(s, l, pane, {150, y}).kind == K::cell && Table::at(s, l, pane, {150, y}).row == row;
        CHECK(seen);
    }
    Table::scroll_by(s, l, pane, {0, -1e9f});
    const double end = s.top;
    CHECK(end > 4900 && end < 5000);
    Table::drag_thumb(s, l, pane, true, 0.0f, 1e6f);
    CHECK(std::abs(s.top - end) < 0.01);
    Table::scroll_by(s, l, pane, {0, 1e9f});
    CHECK(s.top == 0 && s.left == 0);

    PagesState p;
    p.resize(std::vector<mayag::Vec2>(3000, {600, 800}));
    p.sizes[7] = {900, 500};   // a wide one among them
    p.resize(p.sizes);
    for (const int i : {0, 6, 7, 8, 1500, 2999}) {
        const auto r = Pages::place(p, pane, i);
        const auto at = Pages::seen(p, pane, r.origin.y + 1);
        CHECK(at.first == i && at.second >= i && r.origin.x >= Pages::kPad && r.origin.x + r.size.x <= pane.x);
    }
    CHECK(Pages::place(p, pane, 8).origin.y > Pages::place(p, pane, 7).origin.y + Pages::place(p, pane, 7).size.y);
    auto w = std::make_shared<PageWords>();
    w->text = "one two\nthree";
    for (std::size_t i = 0; i < w->text.size(); ++i) {
        w->starts.push_back(i);
        const float x = i < 8 ? static_cast<float>(i) * 10 : static_cast<float>(i - 8) * 10;
        w->boxes.push_back({{100 + x, i < 8 ? 100.0f : 130.0f}, {w->text[i] == '\n' ? 0.0f : 10.0f, 12}});
    }
    p.words[0] = w;
    const float k = Pages::scale(p, pane);
    const auto spot = [&](float x, float y) { const auto r = Pages::place(p, pane, 0); return Pages::letter(p, pane, {r.origin.x + x * k, r.origin.y + y * k}); };
    CHECK(spot(152, 106) && spot(152, 106)->second == 5);
    Pages::pick_word(p, *spot(152, 106));
    CHECK(Pages::selected(p) == "two");
    p.from = spot(101, 106), p.to = spot(400, 136);
    CHECK(Pages::selected(p) == "one two\nthree");
    Pages::pick_line(p, *spot(152, 106));
    CHECK(Pages::selected(p) == "one two");

    // two beside each other, and with the cover alone
    using Side = PagesState::Side;
    p.side = Side::cover, p.relay();
    CHECK(p.row(0) == 0 && p.row(1) == 1 && p.row(2) == 1 && p.first(1) == 1 && p.last_of(0) == 0 && p.last_of(p.row(2999)) == 2999);
    const auto left = Pages::place(p, pane, 1), right = Pages::place(p, pane, 2);
    CHECK(left.origin.y == right.origin.y && right.origin.x == left.origin.x + left.size.x + Pages::kGap && Pages::place(p, pane, 3).origin.y > left.origin.y + left.size.y);
    CHECK(Pages::page_at(p, pane, {right.origin.x + 5, right.origin.y + 5}) == 2 && Pages::page_at(p, pane, {left.origin.x + 5, left.origin.y + 5}) == 1);
    p.side = Side::two, p.relay();
    CHECK(p.row(1) == 0 && p.first(1) == 2);
    p.side = Side::one, p.turns = 1, p.relay();
    CHECK(p.shown(0) == (mayag::Vec2{800, 600}));
    for (int t = 0; t < 4; ++t) {   // a point turned with its page, and back
        const mayag::Vec2 size{600, 800}, at = Pages::turned({{100, 50}, {0, 0}}, size, t).origin, back = Pages::unturned(at, size, t);
        CHECK(back == (mayag::Vec2{100, 50}));
    }
    CHECK(Pages::turned({{0, 0}, {10, 20}}, {600, 800}, 1) == (mayag::Rect{{780, 0}, {20, 10}}));
    p.turns = 0, p.relay();

    // zoomed, what is under the pointer stays there; back and forward
    mayag::ScrollState sc;
    sc.viewport = pane;
    p.go = PagesState::Place{1500, 100, true};
    Pages::arrive(p, sc);
    CHECK(!p.go && Pages::here(p, sc).page == 1500 && std::abs(Pages::here(p, sc).y - 100) < 1);
    const auto part = [&] { const auto q = Pages::place(p, pane, 1500); return (sc.offset.y + 90 - q.origin.y) / q.size.y; };
    const float was = part();
    Pages::rescale(p, sc, {200, 90}, [&] { p.zoom = 3; });
    CHECK(std::abs(part() - was) < 0.002f);
    Pages::jump(p, sc, {20});
    Pages::arrive(p, sc);
    Pages::travel(p, sc, true);
    Pages::arrive(p, sc);
    CHECK(Pages::here(p, sc).page == 1500 && p.back.empty() && p.ahead.size() == 1);
    Pages::travel(p, sc, false);
    CHECK(p.go && p.back.size() == 1 && p.ahead.empty());

    // the outline: what is folded, and where a page is in it
    p.outline = {{0, 0, 0, true, "a"}, {1, 2, 0, false, "b"}, {2, 3, 0, false, "c"}, {0, 9, 0, false, "d"}};
    CHECK(PagesPanel::headings(p) == (std::vector<int>{0, 1, 3}));
    CHECK(PagesPanel::section(p, 1) == 0 && PagesPanel::section(p, 5) == 2 && PagesPanel::section(p, 100) == 3);
    CHECK(PagesPanel::chapter(p, {5}) == 0 && PagesPanel::chapter(p, {9, 1}) == 3);
    CHECK(PagesPanel::chapter_by(p, {5}, 1) == 3 && PagesPanel::chapter_by(p, {12}, 1) == -1);
    CHECK(PagesPanel::chapter_by(p, {12}, -1) == 3 && PagesPanel::chapter_by(p, {9, 1}, -1) == 0 && PagesPanel::chapter_by(p, {0, 1}, -1) == -1);
    p.outline = {{0, 0, 0, true, "the book"}, {1, 2, 50, false, "a"}, {1, 2, 400, false, "b"}};   // (one title over all of it)
    CHECK(PagesPanel::chapter(p, {2, 60}) == 1 && PagesPanel::chapter(p, {2, 500}) == 2 && PagesPanel::chapter_by(p, {2, 60}, 1) == 2);
}

/// A PDF's process, played by this program: a page, a word nobody knows, a form, and it is gone.
int pdf_stand_in() {
    const auto say = [](const std::string& head, const std::string& bytes) { std::printf("%s %zu\n", head.c_str(), bytes.size()); std::fwrite(bytes.data(), 1, bytes.size(), stdout); };
    std::string b;
    const auto put = [&](auto v) { b.append(reinterpret_cast<const char*>(&v), sizeof v); };
    const auto text = [&](std::string_view s) { put(static_cast<std::uint32_t>(s.size())); b += s; };
    put(600.0f), put(800.0f);
    say("sizes 1 0 0", b);
    say("sparkle 1 2 3", "what\nis this");
    b.clear();
    put(0u), put(1u);                        // no marks, a field
    put(7u), put(4u);
    for (const float v : {10.0f, 20.0f, 30.0f, 40.0f}) put(v);
    put(1u | 4u);
    text("Red"), put(2u), text("Red"), text("Blue");
    say("marks 0 1 0", b);
    say("changed 0 0 0", "The file is read-only");
    return 0;
}
void test_pdf_replies() {
    std::printf("a PDF's process: what it says, and its end\n");
    using What = eemacs::app::pdf::Said::What;
    auto reader = std::make_unique<eemacs::app::pdf::Reader>("any.pdf", [] {});
    std::vector<eemacs::app::pdf::Said> said;
    for (int i = 0; i < 2000 && (said.empty() || said.back().what != What::ended); ++i) {
        for (auto& s : reader->settle()) said.push_back(std::move(s));
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(said.size() == 4 && said[0].what == What::sizes && said[1].what == What::marks && said[2].what == What::changed && said[3].what == What::ended);
    if (said.size() != 4) return;
    CHECK(said[1].fields.size() == 1 && said[1].fields[0].size() == 1);
    const auto f = said[1].fields.empty() || said[1].fields[0].empty() ? eemacs::gui::PageField{} : said[1].fields[0][0];
    CHECK(f.id == 7 && f.kind == 4 && f.on && !f.fixed && f.lines && !f.secret && f.says == "Red" && f.choices == (std::vector<std::string>{"Red", "Blue"}));
    CHECK(said[2].w == 0 && said[2].why == "The file is read-only");
#if defined(__unix__) || defined(__APPLE__)
    // what is opened after its end is not what closing it hangs up on
    int pair[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    reader->ask("outline");
    reader.reset();
    char c = 0;
    CHECK(::send(pair[0], "x", 1, MSG_NOSIGNAL | MSG_DONTWAIT) == 1 && ::recv(pair[1], &c, 1, MSG_DONTWAIT) == 1 && c == 'x');
    CHECK(::send(pair[1], "y", 1, MSG_NOSIGNAL | MSG_DONTWAIT) == 1 && ::recv(pair[0], &c, 1, MSG_DONTWAIT) == 1 && c == 'y');
    ::close(pair[0]), ::close(pair[1]);
#endif
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::string_view(argv[1]) == "--pdf-pages") return pdf_stand_in();
    test_target_codec();
    test_widgets();
    test_drop_zones();
    test_themes();
    test_wrapped_height();
    test_lisp_pictures();
    test_picture_zoom();
    test_picture_turns();
    test_steady_popup();
    test_lisp_faces();
    test_tree_algebra();
    test_frame_renders();
    test_work_budget();
    test_mouse();
    test_chrome_clicks();
    test_tall_menu();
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
    test_keys_ahead();
    test_terminal();
    test_sticky_lines();
    test_minimap();
    test_prose();
    test_doc_page();
    test_media();
    test_previews();
    test_pdf_replies();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
