// eemacs-gui-latency — what a person waits for, on the real program and engine
// in mayag's headless window (no rasterising: a real window paints on the GPU).
//
//   eemacs-gui-latency PROJECT FILE... [--check]
//
// Three numbers for each kind of input:
//   ui      the UI thread, from the input to the frame that shows it: while it
//           runs, no other click or key is even looked at (its CPU time, so a
//           busy machine doesn't count against it)
//   lisp    the engine, until it waits for input again (wall clock)
//   apply   the UI thread again, folding the engine's answer into the frame
// --check: fail when the UI thread's typical (median) cost for an input is
// over a frame's budget by far.
// --live: then code is typed into FILE at a person's pace (LIVE_GAP_MS apart,
// 30) with its language server up, each key sent whether Lisp is done with
// the last or not: `wait' is from the key to the frame that has it, by the
// clock, with the popup, the server's answers and the problems all at work.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <unistd.h>

#include "editor/start.hpp"

namespace {

using namespace eemacs::app;
using Clock = std::chrono::steady_clock;

double ms_since(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }
double cpu_ms() {   // this thread's
    std::timespec t{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) * 1e3 + static_cast<double>(t.tv_nsec) / 1e6;
}

struct Series {
    std::vector<double> ui, lisp, apply;
};
double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::ranges::sort(v);
    return v[v.size() / 2];
}
double worst(const std::vector<double>& v) { return v.empty() ? 0 : std::ranges::max(v); }

struct Waited { double ms; char key; std::size_t at; };

/// A line's colours as drawn: each character's that isn't a space.
std::vector<std::uint32_t> visible(std::string_view line, const std::vector<eemacs::core::SyntaxSpan>& runs) {
    std::vector<std::uint32_t> out(line.size(), 0);
    for (const auto& r : runs)
        for (std::size_t i = r.beg; i < r.end && i < line.size(); ++i)
            out[i] = (static_cast<std::uint32_t>(r.syntax) + 1) << 16 | r.face;
    for (std::size_t i = 0; i < line.size(); ++i)
        if (line[i] == ' ' || line[i] == '\t') out[i] = 0;
    return out;
}

template <class A> struct Probe {
    A& app;
    eemacs::elisp::Engine& e;
    std::vector<std::pair<std::string, Series>> rows;

    template <class F> void time(const std::string& name, F&& input) {
        auto it = std::ranges::find(rows, name, [](const auto& r) { return r.first; });
        if (it == rows.end()) it = rows.insert(rows.end(), {name, {}});
        double c0 = cpu_ms();
        input();
        it->second.ui.push_back(cpu_ms() - c0);
        const auto t0 = Clock::now();
        (void)e.wait_idle(20.0);
        it->second.lisp.push_back(ms_since(t0));
        c0 = cpu_ms();
        app.send(EngineFrame{});
        it->second.apply.push_back(cpu_ms() - c0);
        // let animations and background answers land outside the measurement
        for (int i = 0; i < 5; ++i) app.tick();
        (void)e.wait_idle(20.0);
        app.send(EngineFrame{});
    }
    [[nodiscard]] std::optional<mayag::Rect> area() {
        return app.node_rect(eemacs::gui::encode(eemacs::gui::target::TextArea{app.model().selected}));
    }
    void lisp(const std::string& name, const std::string& form) {
        time(name, [&] { g_engine->post(form); app.tick(); });
    }

    std::vector<Waited> waits;
    std::vector<double> key_ui, key_apply, news_apply;
    std::size_t ahead = 0, ahead_wrong = 0, ahead_recoloured = 0;
    /// A letter whose colour goes and comes back: what an eye sees as flicker.
    struct Seen { std::string line; std::vector<std::uint32_t> now, before; std::vector<double> at; };
    Seen drawn_line;
    std::size_t blinks = 0, blinks_around = 0;
    std::map<int, Seen> around;   // the lines near it, by their distance from the last one (typing makes lines above)
    Clock::time_point began = Clock::now();
    void look(const char* why) {
        const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
        if (!w || !w->vp.text) return;
        for (int l = std::max(0, w->vp.point.line - 30), n = w->vp.text->line_count(); l < std::min(n, w->vp.point.line + 40); ++l) {
            if (l == w->vp.point.line) continue;
            auto& d = around[n - l];
            const std::string text(w->vp.text->line(l));
            const auto r = w->vp.text->syntax(l);
            const auto c = visible(text, {r.begin(), r.end()});
            const double at = ms_since(began);
            if (text != d.line) { d = {text, c, c, std::vector<double>(text.size(), at)}; continue; }
            bool told = false;
            for (std::size_t i = 0; i < c.size(); ++i) {
                if (c[i] == d.now[i]) continue;
                if (c[i] == d.before[i] && at - d.at[i] < 400) {
                    ++blinks_around;
                    if (std::getenv("LIVE_BLINKS") && !std::exchange(told, true)) std::printf("  around: at %.0f ms (%.0f ms after) %s: line %d byte %zu of \"%s\"\n", at, at - d.at[i], why, l, i, text.c_str());
                }
                d.before[i] = d.now[i], d.now[i] = c[i], d.at[i] = at;
            }
        }
        const std::string line(w->vp.text->line(w->vp.point.line));
        const auto runs = w->vp.text->syntax(w->vp.point.line);
        const auto col = visible(line, {runs.begin(), runs.end()});
        auto& d = drawn_line;
        const double t = ms_since(began);
        // (the same line, longer or shorter by what was typed: only what stands before that is compared)
        const auto same = static_cast<std::size_t>(std::ranges::mismatch(line, d.line).in1 - line.begin());
        const bool on = same + 3 >= std::min(line.size(), d.line.size()) && same > 0;
        d.now.resize(line.size()), d.before.resize(line.size()), d.at.resize(line.size());
        bool said = false;
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (!on || i >= same) { d.now[i] = d.before[i] = col[i], d.at[i] = t; continue; }
            if (col[i] == d.now[i]) continue;
            if (col[i] == d.before[i] && t - d.at[i] < 400) {
                ++blinks;
                if (std::getenv("LIVE_BLINKS") && !std::exchange(said, true)) std::printf("  blink at %.0f ms (%.0f ms after) %s: byte %zu of \"%s\"\n", t, t - d.at[i], why, i, line.c_str());
            }
            d.before[i] = d.now[i], d.now[i] = col[i], d.at[i] = t;
        }
        d.line = line;
    }
    /// Frames Lisp made by itself (a server's answer, a timer): what folding one in costs.
    void news(std::shared_ptr<const eemacs::core::Snapshot>& seen) {
        auto now = e.snapshot();
        if (now == seen) return;
        seen = std::move(now);
        const double c0 = cpu_ms();
        app.send(EngineFrame{});
        news_apply.push_back(cpu_ms() - c0);
        look("by Lisp itself");
    }
    void live(std::string_view text, double gap_ms) {
        auto seen = e.snapshot();
        for (std::size_t i = 0; i < text.size(); ++i) {
            const auto t0 = Clock::now();
            double c0 = cpu_ms();
            if (text[i] == '\n') app.window().press_key(mayag::Key::enter);
            else app.window().type(std::string(1, text[i]));
            app.tick();
            key_ui.push_back(cpu_ms() - c0);
            look("a key");
            // drawn already, by the window itself, in the frame the key came in?
            const bool drawn = !app.model().ahead.empty() && app.model().ahead.back().seq == g_engine->sent();
            struct Shown { std::string line; eemacs::gui::Pos point; std::vector<eemacs::core::SyntaxSpan> runs; };
            const auto shown = [&]() -> Shown {
                const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
                if (!w || !w->vp.text) return {};
                const auto runs = w->vp.text->syntax(w->vp.point.line);
                return {std::string(w->vp.text->line(w->vp.point.line)), w->vp.point, {runs.begin(), runs.end()}};
            };
            const Shown guess = drawn ? shown() : Shown{};
            if (drawn) ++ahead;
            (void)e.wait_for(g_engine->keys_sent(), 20.0);
            waits.push_back({ms_since(t0), text[i], i});
            seen = e.snapshot();
            c0 = cpu_ms();
            app.send(EngineFrame{});
            key_apply.push_back(cpu_ms() - c0);
            look("Lisp's frame of a key");
            if (drawn) {   // was it what Lisp then drew?
                const Shown truth = shown();
                if (truth.line != guess.line || truth.point != guess.point) {
                    ++ahead_wrong;
                    if (ahead_wrong <= 5) std::printf("  drawn ahead wrong at key %zu (%c): \"%s\" was \"%s\"\n", i, text[i], guess.line.c_str(), truth.line.c_str());
                } else if (visible(truth.line, truth.runs) != visible(guess.line, guess.runs)) {
                    ++ahead_recoloured;
                    if (std::getenv("LIVE_COLOURS")) {
                        const auto say = [](const Shown& s) {
                            std::string o;
                            for (const auto& r : s.runs) o += " " + std::to_string(r.beg) + "-" + std::to_string(r.end) + ":" + std::to_string(static_cast<int>(r.syntax)) + "/" + std::to_string(r.face);
                            return o;
                        };
                        std::printf("  colours at key %zu (%c) \"%s\"\n    ahead%s\n    lisp %s\n", i, text[i], truth.line.c_str(), say(guess).c_str(), say(truth).c_str());
                    }
                }
            }
            while (ms_since(t0) < gap_ms) {
                ::usleep(500);
                news(seen);
            }
        }
    }
};

double pct(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::ranges::sort(v);
    return v[std::min(v.size() - 1, static_cast<std::size_t>(p * static_cast<double>(v.size())))];
}

} // namespace

int main(int argc, char** argv) {
    eemacs::elisp::LispScope lisp;
    if (const auto rc = run_batch(argc, argv)) return *rc;
    bool check = false, live = false;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--check") check = true;
        else if (std::string_view(argv[i]) == "--live") live = true;
        else args.push_back(std::filesystem::absolute(argv[i]).string());
    }
    if (args.size() < 2) {
        std::fprintf(stderr, "usage: eemacs-gui-latency PROJECT FILE... [--check]\n");
        return 2;
    }
    g_start_beginner = true;
    g_first_run = false;
    auto t0 = Clock::now();
    if (!start_backend({args[0]})) {
        std::printf("skipped: no Emacs Lisp for elispp\n");
        return 77;
    }
    const double t_backend = ms_since(t0);
    mayag::AppConfig cfg;
    cfg.size = {1440, 900};
    cfg.fonts = fonts();
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    t0 = Clock::now();
    return mayag::run_headless<App>(std::move(cfg), [&](auto& app) {
        const double t_window = ms_since(t0);
        app.window().set_raster(false);
        Probe p{app, eemacs::elisp::engine(), {}};
        (void)p.e.wait_idle(20.0);
        app.send(EngineFrame{});

        for (std::size_t i = 1; i < args.size(); ++i)
            p.lisp("open a file", "(eemacs-open-from-panel " + eemacs::elisp::lisp_str(args[i]) + ")");
        for (int r = 0; r < 3; ++r)
            for (std::size_t i = 1; i < args.size(); ++i)
                p.lisp("switch tab", "(eemacs-tab-click " + std::to_string(app.model().snapshot->selected) + " " +
                                         eemacs::elisp::lisp_str(std::filesystem::path(args[i]).filename().string()) + ")");
        if (const auto r = p.area()) {
            const auto at = [&](float x, float y) { return mayag::Vec2{r->origin.x + x, r->origin.y + y}; };
            for (int i = 0; i < 20; ++i)
                p.time("move pointer", [&] { app.window().move_to(at(80.0f + static_cast<float>(i) * 17, 40.0f + static_cast<float>(i) * 23)); app.tick(); });
            for (int i = 0; i < 20; ++i)
                p.time("click text", [&] { app.window().click(at(120.0f + static_cast<float>(i * 7), 40.0f + static_cast<float>((i * 97) % 500)), mayag::MouseButton::left, 1); app.tick(); });
            for (int i = 0; i < 30; ++i)
                p.time("wheel", [&] { app.window().scroll(at(200, 300), {0, -60}); app.tick(); });
        }
        // type into code, and save it: a copy, never the file itself
        const auto dir = std::filesystem::temp_directory_path() / ("eemacs-latency-" + std::to_string(::getpid()));
        std::filesystem::create_directories(dir);
        const auto copy = dir / std::filesystem::path(args[1]).filename();
        std::filesystem::copy_file(args[1], copy, std::filesystem::copy_options::overwrite_existing);
        p.lisp("switch tab", "(find-file " + eemacs::elisp::lisp_str(copy.string()) + ")");
        if (std::getenv("EEMACS_LATENCY_AT_END")) p.lisp("switch tab", "(goto-char (point-max))");
        for (const char c : std::string_view("int latency = 1;"))
            p.time("type a key", [&] { app.window().type(std::string(1, c)); app.tick(); });
        for (int i = 0; i < 4; ++i) {
            p.time("type a key", [&] { app.window().type("x"); app.tick(); });
            p.lisp("save", "(save-buffer)");
        }
        for (int i = 0; i < 4; ++i) p.time("focus window", [&] { app.send(Focused{true}); });
        for (int i = 0; i < 3; ++i) {
            p.lisp("open palette", "(call-interactively 'execute-extended-command)");
            for (const char c : std::string_view("theme"))
                p.time("palette key", [&] { app.window().type(std::string(1, c)); app.tick(); });
            p.time("close palette", [&] { app.window().press_key(mayag::Key::escape); app.tick(); });
        }

        if (live) {
            // the server takes the file up in its own time
            const auto up = Clock::now();
            std::string server;
            while (ms_since(up) < 15000 && (server = p.e.eval("(and (fboundp 'eglot-current-server) (eglot-current-server) (eglot-managed-p) t)")) != "t") {
                ::usleep(20000);
                app.send(EngineFrame{});
            }
            (void)p.e.wait_idle(20.0);
            const char* gap = std::getenv("LIVE_GAP_MS");
            const char* typed = std::getenv("LIVE_TEXT");
            p.e.eval("(progn (goto-char (point-max)) (insert \"\\nvoid live_probe() {\\n\\n}\\n\") (forward-line -2))");
            (void)p.e.wait_idle(20.0);
            app.send(EngineFrame{});
            const std::string code = typed ? typed
                         : "std::vector<std::string> names;\nnames.push_back(std::to_string(42));\n"
                           "for (const auto& name : names) {\nstd::printf(\"%s\", name.c_str());\n"
                           "std::sort(names.begin(), names.end());\nint wrong = missing_thing + names.size();\n"
                           "std::string joined = names.front() + names.back();\nreturn;\n";
            const double up_ms = ms_since(up);
            // twice: what the window learns of Lisp's colours the first time (ahead.cpp) it uses the second
            for (int pass = 0; pass < 2; ++pass) {
                const std::size_t keys0 = p.waits.size(), ahead0 = p.ahead, wrong0 = p.ahead_wrong, other0 = p.ahead_recoloured, blinks0 = p.blinks, near0 = p.blinks_around;
                p.live(code, gap ? std::atof(gap) : 30.0);
                std::printf("live typing (%s), %s time: %zu keys, drawn ahead of Lisp in the frame the key came in: %zu; "
                            "Lisp's frame had other text %zu times, other colours %zu; letters whose colour blinked: %zu, on the lines around it: %zu\n",
                            copy.filename().c_str(), pass ? "second" : "first", p.waits.size() - keys0, p.ahead - ahead0,
                            p.ahead_wrong - wrong0, p.ahead_recoloured - other0, p.blinks - blinks0, p.blinks_around - near0);
            }
            std::vector<double> w;
            for (const auto& k : p.waits) w.push_back(k.ms);
            std::printf("  language server %s (waited %.0f ms for it)\n", server == "t" ? "up" : "not up", up_ms);
            std::printf("  key to Lisp's frame of it   p50 %.2f  p95 %.2f  p99 %.2f  worst %.2f ms\n", pct(w, 0.5), pct(w, 0.95), pct(w, 0.99), worst(w));
            std::printf("  ui on a key (the frame that has its letter)  p50 %.2f  worst %.2f ms;  folding Lisp's frame of it in  p50 %.2f  worst %.2f ms\n", median(p.key_ui),
                        worst(p.key_ui), median(p.key_apply), worst(p.key_apply));
            std::printf("  frames Lisp made by itself: %zu, folding one in  p50 %.2f  worst %.2f ms\n", p.news_apply.size(),
                        median(p.news_apply), worst(p.news_apply));
            auto slow = p.waits;
            std::ranges::sort(slow, std::greater{}, &Waited::ms);
            for (std::size_t i = 0; i < std::min<std::size_t>(5, slow.size()); ++i)
                std::printf("  slowest: %.2f ms at key %zu (%s)\n", slow[i].ms, slow[i].at,
                            slow[i].key == '\n' ? "Enter" : std::string(1, slow[i].key).c_str());
        }

        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::printf("start: engine %.0f ms, window %.0f ms\n", t_backend, t_window);
        std::printf("%-14s %4s | %8s %8s | %8s %8s | %8s %8s   (ms: median, worst)\n", "", "n", "ui", "", "lisp", "", "apply", "");
        bool ok = true;
        for (const auto& [name, s] : p.rows) {
            std::printf("%-14s %4zu | %8.2f %8.2f | %8.2f %8.2f | %8.2f %8.2f\n", name.c_str(), s.ui.size(), median(s.ui), worst(s.ui),
                        median(s.lisp), worst(s.lisp), median(s.apply), worst(s.apply));
            if (check && (median(s.ui) > 16.0 || median(s.apply) > 16.0)) {
                std::printf("  FAIL: the UI thread is held longer than a frame\n");
                ok = false;
            }
        }
        std::printf("updates over jaal's budget: %llu\n", static_cast<unsigned long long>(app.slow_folds()));
        return ok ? 0 : 1;
    });
}
