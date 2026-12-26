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

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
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
};

} // namespace

int main(int argc, char** argv) {
    eemacs::elisp::LispScope lisp;
    if (const auto rc = run_batch(argc, argv)) return *rc;
    bool check = false;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--check") check = true;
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
