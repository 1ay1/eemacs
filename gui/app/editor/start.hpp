#pragma once
// eemacs::app — starting the backend exactly as `eemacs-gui` does: ⌘ keys,
// faces, custom.el, the project, the files asked for, the start page.
// Header-only: only the executables link the engine (eemacs_link_elisp), so
// the editor library itself stays engine-free. Used by main.cpp and by the
// `startup` snapshot scene, so the scene sees what the user sees.

#include "editor/program.hpp"

#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/elisp.hpp>
#include <eemacs/elisp/engine.hpp>
#endif

namespace eemacs::app {

/// A path as a Lisp string literal.
[[nodiscard]] inline std::string lisp_path(const std::string& path) {
    std::string s = "\"";
    for (const char c : path) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

/// `eemacs-gui --batch-eval FORM`: this program as a headless Lisp process —
/// no window, no config — that evaluates FORM and exits 0, or prints the
/// error and exits 1. The package installer runs one per package, so a
/// download never holds up the editor's own Lisp.
[[nodiscard]] inline std::optional<int> run_batch(int argc, char** argv) {
    if (argc < 3 || std::string_view(argv[1]) != "--batch-eval") return std::nullopt;
#if EEMACS_HAVE_ELISP
    auto& engine = eemacs::elisp::engine();
    if (!engine.ok()) { std::fprintf(stderr, "eemacs: no Emacs Lisp to run\n"); return 1; }
    bool ok = false;
    const auto out = engine.eval(argv[2], &ok);
    std::fprintf(ok ? stdout : stderr, "%s\n", out.c_str());
    return ok ? 0 : 1;
#else
    return 1;
#endif
}

/// This program, as the package installer starts it: (PROGRAM "--batch-eval"),
/// or nil where the executable can't be found.
[[nodiscard]] inline std::string installer_lisp() {
    std::error_code ec;
    const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec || self.empty()) return "nil";
    return "(list " + lisp_path(self.string()) + " \"--batch-eval\")";
}

/// The user's GNU Emacs init file (core::emacs_init_file()), set by the real
/// launch; tests leave it empty so a machine's ~/.emacs.d never leaks in.
inline std::filesystem::path g_emacs_init;

/// Start the backend: ⌘ keys, the project, the files asked for. False if
/// there is no Emacs Lisp to run (no Emacs install for elispp to load).
inline bool start_backend(const std::vector<std::string>& args) {
#if EEMACS_HAVE_ELISP
    eemacs::elisp::install();   // init.el runs in the engine, before the frame
    auto& engine = eemacs::elisp::engine();
    if (!engine.ok()) return false;
    // ⌘S, ⌘P, ⌘Z… as Lisp bindings (s- keys), like GNU Emacs on a Mac
    (void)engine.eval(eemacs::core::cmd_keys_lisp());
    // a colour display with eemacs's themes as deftheme files, before init.el
    (void)engine.eval(faces_setup_lisp());
    // custom.el is Customize's file: options the Settings page saved apply
    // before init.el, which loads after it and wins (as in GNU Emacs)
    {
        std::string list = "(list";
        for (const auto& a : args) list += " " + lisp_path(a);
        (void)engine.eval("(eemacs--before-init " + list + "))");
        // packages init.el asks for install after startup, in this program
        (void)engine.eval("(setq eemacs--installer " + installer_lisp() + ")");
    }
    if (!g_config_path.empty()) {
        const auto cf = std::filesystem::path(g_config_path) / "custom.el";
        (void)engine.eval("(progn (setq custom-file " + lisp_path(cf.string()) + ")"
                          " (with-demoted-errors \"custom.el: %S\" (load custom-file t t)))");
        // then init.el, before the command line's files are visited (Emacs's
        // order): modes it turns on (corfu, a theme, hooks) see those buffers open.
        // An Emacs user without an eemacs init.el gets their GNU Emacs one
        // (~/.emacs.d/init.el...), loaded as GNU loads it
        const auto own = std::filesystem::path(g_config_path) / "init.el";
        std::error_code ec;
        const bool emacs_profile = g_start_emacs ||
            (!g_start_beginner && eemacs::core::load_custom(g_config_path).get("eemacs-profile") == "'emacs");
        if (!std::filesystem::exists(own, ec) && emacs_profile && !g_emacs_init.empty()) {
            (void)engine.eval("(eemacs--gnu-pre-init " + lisp_path(g_emacs_init.string()) + ")");
            g_init_result = eemacs::core::read_init_file(g_emacs_init);
        } else {
            g_init_result = eemacs::core::read_init(g_config_path);
        }
    }
    // init.el is done: after-init-hook (packages finish setting up there)
    (void)engine.eval("(eemacs--after-init)");
    // the project: a folder given on the command line, else the repository
    // the first file is in, else where we were started
    std::filesystem::path where = std::filesystem::current_path();
    std::vector<std::string> files;
    for (const auto& a : args) {
        std::error_code ec;
        if (std::filesystem::is_directory(a, ec)) where = a;
        else files.push_back(a);
    }
    if (!files.empty() && args.size() == files.size()) where = files.front();
    const auto root = eemacs::core::Project::root_of(where);
    g_project = std::make_shared<const eemacs::core::Project>(eemacs::core::Project::scan(root));
    (void)engine.eval("(setq default-directory " + lisp_path(root.string() + "/") + ")");
    for (const auto& f : files)
        (void)engine.eval("(find-file " + lisp_path(std::filesystem::absolute(f).string()) + ")");
    // recent files kept with the config; nothing opened: the start page
    const auto cfg = g_config_path.empty() ? std::string("/tmp/eemacs-no-config") : g_config_path;
    std::error_code ec;
    std::filesystem::create_directories(cfg, ec);
    (void)engine.eval("(eemacs-start " + lisp_path(cfg) + " t)");
    engine.wait_idle();
    g_engine = &engine.link();
    return true;
#else
    (void)args;
    return false;
#endif
}

} // namespace eemacs::app
