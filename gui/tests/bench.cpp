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

#include "demo/program.hpp"
#include "demo/reduce.hpp"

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
    cfg.fonts = demo::fonts();
    cfg.theme = themes::eemacs_mocha.chrome;
    return mayag::run_headless<demo::App>(std::move(cfg), [&](auto& app) {
        for (int i = 0; i < 3; ++i) app.tick();
        auto& m = const_cast<demo::Model&>(app.model());
        m.overlay = demo::overlay::None{};
        demo::Buffer* b = nullptr;
        for (auto& x : m.buffers)
            if (x.info.name == "text_area.cpp") b = &x;
        const std::string src = big_source(lines);
        const double t_load = best_ms(1, [&] { b->text = Text::make(src, Lang::cpp); });
        b->decorations.clear();
        for (int li = 0; li < b->text->line_count(); ++li)
            for (std::size_t at = b->text->line(li).find("value"); at != std::string_view::npos;
                 at = b->text->line(li).find("value", at + 1))
                b->decorations.push_back({{{li, static_cast<int>(at)}, {li, static_cast<int>(at) + 5}}, Highlight::lazy});
        Window* w = find_window(m.tree, WindowId{1});
        m.selected = w->id;
        demo::show(*w, *b);
        w->vp.point = {lines / 2, 4};
        w->vp.scroll->offset = {0, static_cast<float>(lines / 2 - 10) * m.look.line_h};
        for (int i = 0; i < 3; ++i) app.tick();
        if (keys_only) {
            for (int i = 0; i < 4000; ++i) app.send(demo::Typed{"x"});
            return 0;
        }

        const double t_frame = best_ms(5, [&] { demo::show(*w, *b); app.tick(); });
        const double t_key = best_ms(5, [&] { app.send(demo::Typed{"x"}); });
        const double t_key_frame = best_ms(5, [&] { app.send(demo::Typed{"y"}); app.tick(); });
        const double t_scroll = best_ms(5, [&] {
            app.send(demo::KeyMsg{[] { mayag::KeyEvent e; e.key = mayag::Key::page_down; return e; }()});
            app.tick();
        });
        std::printf("window (software paint), %d lines, %zu highlights, 1440x900\n", lines, b->decorations.size());
        std::printf("  load file       %8.2f ms\n", t_load);
        std::printf("  frame           %8.2f ms\n", t_frame);
        std::printf("  keystroke       %8.2f ms\n", t_key);
        std::printf("  key + frame     %8.2f ms   (budget at 120 Hz: 8.33 ms)\n", t_key_frame);
        std::printf("  page + frame    %8.2f ms\n", t_scroll);
        return 0;
    });
}
