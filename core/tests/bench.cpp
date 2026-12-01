// eemacs-core-bench — the document on a big file: load, one keystroke, Enter,
// and a block comment opened at the top (the worst case: relex everything).

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

#include <eemacs/core/document.hpp>

namespace {
using Clock = std::chrono::steady_clock;
std::string big_source(int lines) {
    std::string s;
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
template <class F> double best_us(int reps, F&& f) {
    double best = 1e18;
    for (int r = 0; r < reps; ++r) {
        const auto t0 = Clock::now();
        f();
        best = std::min(best, std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
    }
    return best;
}
}  // namespace

int main(int argc, char** argv) {
    using namespace eemacs::core;
    const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
    const std::string src = big_source(n);
    Document d;
    const double load = best_us(3, [&] { d = Document::from(src, Lang::cpp); });
    // an edit is a TextEdit over the lines it touches: build it the way the editor will (one line, not the file)
    const auto edit_at = [&](int line, int col, std::string_view text) {
        const std::string l(d.line(line));
        TextEdit e;
        e.first = line;
        e.lines.resize(static_cast<std::size_t>(line));   // unused prefix, never read
        auto r = replace_range(std::vector<std::string>{l}, {0, col}, {0, col}, text);
        for (auto& x : r.lines) e.lines.push_back(std::move(x));
        e.added = r.added;
        e.removed = 0;
        e.first_to = line + r.first_to;
        e.changed = true;
        return e;
    };
    int relexed = 0;
    const auto timed_apply = [&](int line, int col, std::string_view text) {
        const TextEdit e = edit_at(line, col, text);   // built outside the timing: the editor's edit is O(touched lines)
        const auto t0 = Clock::now();
        d = d.apply(e, &relexed);
        return std::chrono::duration<double, std::micro>(Clock::now() - t0).count();
    };
    double key = 1e18, enter = 1e18;
    for (int r = 0; r < 20; ++r) key = std::min(key, timed_apply(n / 2, 4, "x"));
    const int key_relexed = relexed;
    for (int r = 0; r < 20; ++r) enter = std::min(enter, timed_apply(n / 2, 4, "\n"));
    const double comment = best_us(3, [&] { (void)d.apply(edit_at(0, 0, "/*"), &relexed); });
    const int comment_relexed = relexed;
    // the same edit as the editor makes it: the screen ends at line 60, the rest is idle work
    Document opened;
    const double comment_screen = best_us(3, [&] { opened = d.apply(edit_at(0, 0, "/*"), &relexed, 60); });
    const int screen_relexed = relexed;
    double slice = 0;
    int slices = 0;
    while (opened.stale_from()) {
        const auto t0 = Clock::now();
        opened = opened.lex_more(2000);
        slice = std::max(slice, std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
        ++slices;
    }
    std::printf("document, %d lines\n", d.line_count());
    std::printf("  load + lex          %10.0f us\n", load);
    std::printf("  keystroke           %10.1f us   (relexed %d line)\n", key, key_relexed);
    std::printf("  Enter               %10.1f us\n", enter);
    std::printf("  open /* at the top  %10.0f us   (relexed %d lines: the worst case, unbounded)\n", comment, comment_relexed);
    std::printf("    ... as typed      %10.1f us   (relexed %d lines on screen; the rest in %d idle slices of <= %.0f us)\n",
                comment_screen, screen_relexed, slices, slice);
    return 0;
}
