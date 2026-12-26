// eemacs-gui-bench — what typing and drawing cost on a big file.
//
// The same 100k-line buffer as the terminal bench, in the headless window.
// "keystroke" is the model update alone; "key + frame" adds building the
// widget tree, layout and painting with mayag's software rasteriser (a
// real window paints on the GPU, so that part is an upper bound).
// `eemacs-gui-bench N keys` types for a while (for a profiler to attach).

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

#include "editor/program.hpp"
#include "editor/reduce.hpp"

namespace {

using Clock = std::chrono::steady_clock;

std::string big_source(int lines) {
    std::string s;
    s.reserve(static_cast<std::size_t>(lines) * 48);
    for (int i = 0; i < lines; ++i) {
        switch (i % 6) {
        case 0: s += "int function_" + std::to_string(i) + "(int value) {\n"; break;
        case 1: s += "    // keep the value in range before using it\n"; break;
        case 2: s += "    const auto x = value * 2 + " + std::to_string(i % 97) + ";\n"; break;
        case 3: s += "    if (x > 100) return compute(\"limit\", x);\n"; break;
        case 4: s += "    return x;\n"; break;
        default: s += "}\n"; break;
        }
    }
    s.pop_back();
    return s;
}

template <class F> double best_ms(int reps, F&& f) {
    double best = 1e18;
    for (int r = 0; r < reps; ++r) {
        const auto t0 = Clock::now();
        f();
        best = std::min(best, std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
    }
    return best;
}

}  // namespace

int main(int argc, char** argv) {
    const int lines = argc > 1 ? std::atoi(argv[1]) : 100000;
    const bool keys_only = argc > 2 && std::strcmp(argv[2], "keys") == 0;
    using namespace eemacs::gui;
    mayag::AppConfig cfg;
    cfg.size = {1440, 900};
    cfg.fonts = eemacs::app::fonts();
    cfg.theme = themes::eemacs_mocha.chrome;
    return mayag::run_headless<eemacs::app::App>(std::move(cfg), [&](auto& app) {
        for (int i = 0; i < 3; ++i) app.tick();
        auto& m = const_cast<eemacs::app::Model&>(app.model());
        m.overlay = eemacs::app::overlay::None{};
        eemacs::app::Buffer* b = nullptr;
        for (auto& x : m.buffers)
            if (x.info.name == "text_area.cpp") b = &x;
        const std::string src = big_source(lines);
        const double t_load = best_ms(1, [&] { b->text = Text::make(src, Lang::cpp); });
        b->decorations = eemacs::core::search_matches(b->text->line_count(), [&](int i) { return b->text->line(i); }, "value");
        Window* w = find_window(m.tree, WindowId{1});
        m.selected = w->id;
        eemacs::app::show(*w, *b);
        w->vp.point = {lines / 2, 4};
        w->vp.pos.to(lines / 2 - 10, b->text->line_count());
        for (int i = 0; i < 3; ++i) app.tick();
        // `cpu` as a third argument: no rasterising (what a GPU window's CPU pays)
        if (argc > 3 && std::strcmp(argv[3], "cpu") == 0) app.window().set_raster(false);
        if (keys_only) {
            for (int i = 0; i < 4000; ++i) app.send(eemacs::app::Typed{"x"});
            return 0;
        }
        if (argc > 2 && std::strcmp(argv[2], "scroll") == 0) {
            const auto ta = eemacs::gui::encode(eemacs::gui::target::TextArea{w->id});
            for (int i = 0; i < 4000; ++i)
                app.send(eemacs::app::Wheel{mayag::Scrolled{.node = ta, .local = {400, 300}, .delta = {0, (i / 400) % 2 ? 3.7f : -3.7f}}});
            return 0;
        }
        if (argc > 2 && std::strcmp(argv[2], "drag") == 0) {
            const auto div = eemacs::gui::encode(eemacs::gui::target::Divider{eemacs::gui::SplitId{1}, 0});
            app.send(eemacs::app::Press{mayag::Pressed{.node = div, .local = {2, 300}}});
            for (int i = 0; i < 4000; ++i) {
                const float x = 3.0f * static_cast<float>((i % 200) < 100 ? i % 100 : 100 - i % 100);
                app.send(eemacs::app::Drag{mayag::Dragged{.node = div, .local = {2, 300}, .travel = {mayag::Vec2{x, 0}}}});
            }
            return 0;
        }
        // the window's edge dragged: a new size every frame
        const auto resize_step = [&](int i) {
            const float d = 4.0f * static_cast<float>((i % 100) < 50 ? i % 50 : 50 - i % 50);
            app.window().resize({1440 - d, 900 - d * 0.5f});
            app.tick();
        };
        if (argc > 2 && std::strcmp(argv[2], "resize") == 0) {
            for (int i = 0; i < 4000; ++i) resize_step(i);
            return 0;
        }

        const double t_frame = best_ms(5, [&] { eemacs::app::show(*w, *b); app.tick(); });
        // the update alone (the editor's work for a key); the runtime's draw is "key + frame"
        const double t_key = best_ms(5, [&] { (void)eemacs::app::update(m, eemacs::app::Typed{"x"}); });
        const double t_key_frame = best_ms(5, [&] { app.send(eemacs::app::Typed{"y"}); app.tick(); });
        const double t_scroll = best_ms(5, [&] {
            app.send(eemacs::app::KeyMsg{[] { mayag::KeyEvent e; e.key = mayag::Key::page_down; return e; }()});
            app.tick();
        });
        // a trackpad: fractional pixel deltas, one per frame (what scrolling actually is)
        const auto ta = eemacs::gui::encode(eemacs::gui::target::TextArea{w->id});
        double t_smooth = 0;
        for (int i = 0; i < 60; ++i) {
            const auto t0 = Clock::now();
            app.send(eemacs::app::Wheel{mayag::Scrolled{.node = ta, .local = {400, 300}, .delta = {0, -3.7f}}});
            const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
            if (i >= 10) t_smooth = std::max(t_smooth, ms);
        }
        // dragging the divider between the two panes, a few pixels per frame
        double t_drag = 0;
        {
            const auto div = eemacs::gui::encode(eemacs::gui::target::Divider{eemacs::gui::SplitId{1}, 0});
            app.send(eemacs::app::Press{mayag::Pressed{.node = div, .local = {2, 300}}});
            for (int i = 0; i < 40; ++i) {
                const auto t0 = Clock::now();
                app.send(eemacs::app::Drag{mayag::Dragged{.node = div, .local = {2, 300}, .travel = {mayag::Vec2{3.0f * static_cast<float>(i + 1), 0}}}});
                const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
                if (i >= 5) t_drag = std::max(t_drag, ms);
            }
        }
        double t_resize = 0;
        for (int i = 0; i < 40; ++i) {
            const auto t0 = Clock::now();
            resize_step(i + 1);
            const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
            if (i >= 5) t_resize = std::max(t_resize, ms);
        }
        std::printf("window (software paint), %d lines, %zu highlights, 1440x900\n", lines, b->decorations.size());
        std::printf("  load file       %8.2f ms\n", t_load);
        std::printf("  frame           %8.2f ms\n", t_frame);
        std::printf("  keystroke       %8.2f ms\n", t_key);
        std::printf("  key + frame     %8.2f ms   (budget at 120 Hz: 8.33 ms)\n", t_key_frame);
        std::printf("  page + frame    %8.2f ms\n", t_scroll);
        std::printf("  trackpad scroll %8.2f ms   (worst frame)\n", t_smooth);
        std::printf("  divider drag    %8.2f ms   (worst frame)\n", t_drag);
        std::printf("  window resize   %8.2f ms   (worst frame)\n", t_resize);
        return 0;
    });
}
