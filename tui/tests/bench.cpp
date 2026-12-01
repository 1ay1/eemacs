// eemacs-tui-bench — what typing and drawing cost on a big file.
//
// A 100k-line C++ buffer (with a search highlight on every "value") is shown
// in the code pane; then: a keystroke, a scroll, a full frame. Times are
// per operation, best of a few runs, so they read as "how long the editor
// is busy" rather than averages smeared by warm-up.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

#include <maya/dsl.hpp>
#include <maya/print.hpp>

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
    using namespace eemacs::tui;
    demo::Model m = demo::initial_model();
    m.overlay = demo::overlay::None{};
    demo::Buffer* b = nullptr;
    for (auto& x : m.buffers)
        if (x.info.name == "text_area.cpp") b = &x;
    const std::string src = big_source(lines);
    const auto t_load = best_ms(1, [&] { b->text = Text::make(src, Lang::cpp); });
    // a search for "value": every match highlighted (isearch's lazy highlight)
    b->decorations.clear();
    for (int li = 0; li < b->text->line_count(); ++li)
        for (std::size_t at = b->text->line(li).find("value"); at != std::string_view::npos;
             at = b->text->line(li).find("value", at + 1))
            b->decorations.push_back({{{li, static_cast<int>(at)}, {li, static_cast<int>(at) + 5}}, Face::lazy_highlight});
    b->scroll_marks.clear();
    for (const auto& d : b->decorations) b->scroll_marks.push_back({d.range.beg.line});
    Window* w = find_window(m.tree.root, WindowId{1});
    m.selected = w->id;
    demo::show(m, *w, *b);
    w->vp.point = {lines / 2, 4};
    w->vp.top = lines / 2 - 10;

    const int W = 160, H = 50;
    const auto frame = [&] {
        using namespace maya::dsl;
        const auto root = (box()(demo::frame(m).build()) | width(W) | height(H)).build();
        (void)maya::render_to_string(root, W);
    };
    frame();
    const double t_frame = best_ms(5, frame);
    const double t_key = best_ms(5, [&] { (void)demo::update(m, demo::Key{{.key = maya::CharKey{U'x'}}}); });
    const double t_key_frame = best_ms(5, [&] {
        (void)demo::update(m, demo::Key{{.key = maya::CharKey{U'y'}}});
        frame();
    });
    const double t_scroll = best_ms(5, [&] {
        (void)demo::update(m, demo::Key{{.key = maya::SpecialKey::PageDown}});
        frame();
    });
    std::printf("terminal, %d lines, %zu highlights, %dx%d cells\n", lines, b->decorations.size(), W, H);
    std::printf("  load file       %8.2f ms\n", t_load);
    std::printf("  frame           %8.2f ms\n", t_frame);
    std::printf("  keystroke       %8.2f ms\n", t_key);
    std::printf("  key + frame     %8.2f ms   (budget at 120 Hz: 8.33 ms)\n", t_key_frame);
    std::printf("  page + frame    %8.2f ms\n", t_scroll);
    return 0;
}
