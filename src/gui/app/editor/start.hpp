#pragma once
// eemacs::app — starting the backend exactly as `eemacs-gui` does. The
// sequence itself (GNU's startup order: custom.el, early-init.el, packages,
// init.el, hooks, the files asked for) is eemacs::elisp::start, shared with
// the terminal frontend; this adds the GUI's faces and keeps what it learns.
// Header-only: only the executables link the engine (eemacs_link_elisp).

#include "editor/program.hpp"

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/startup.hpp>
#endif

namespace eemacs::app {

/// The user's GNU Emacs init file (core::emacs_init_file()), set by the real
/// launch; tests leave it empty so a machine's ~/.emacs.d never leaks in.
inline std::filesystem::path g_emacs_init;

#if EEMACS_HAVE_ELISP
using eemacs::elisp::installer_lisp;
using eemacs::elisp::run_batch;
inline void preload() { eemacs::elisp::preload_commands(kOwnCommands); }
[[nodiscard]] inline std::string lisp_path(const std::string& p) { return eemacs::elisp::lisp_str(p); }
#else
inline void preload() {}
[[nodiscard]] inline std::optional<int> run_batch(int, char**) { return std::nullopt; }
#endif

/// Headless tools and tests: let the workers' folder and git reads
/// (read_wanted) land, as they do between two inputs in a window.
template <class A> void await_reads(A& app) {
    for (int i = 0; i < 1000 && (app.model().rescanning || app.model().heads_reading > 0); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        app.tick();
    }
}

/// Start the backend. False if there is no Emacs Lisp to run (no Emacs
/// install for elispp to load). `whole_tree`: see StartOptions.
inline bool start_backend(const std::vector<std::string>& args, bool whole_tree = true) {
#if EEMACS_HAVE_ELISP
    auto started = eemacs::elisp::start({.args = args, .config = g_config_path, .emacs_init = g_emacs_init,
                                         .force_emacs = g_start_emacs, .force_beginner = g_start_beginner,
                                         .faces_lisp = faces_setup_lisp(),
                                         .frontend_commands = {std::begin(kOwnCommands), std::end(kOwnCommands)},
                                         .whole_tree = whole_tree});
    if (!started) return false;
    if (!g_config_path.empty()) g_init_result = std::move(started->init);
    g_project = std::move(started->project);
    g_engine = &eemacs::elisp::engine().link();
    return true;
#else
    (void)args;
    return false;
#endif
}

} // namespace eemacs::app
