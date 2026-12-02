#pragma once
// eemacs::app — starting the backend exactly as `eemacs-gui` does: ⌘ keys,
// faces, custom.el, the project, the files asked for, the start page.
// Header-only: only the executables link the engine (eemacs_link_elisp), so
// the editor library itself stays engine-free. Used by main.cpp and by the
// `startup` snapshot scene, so the scene sees what the user sees.

#include "editor/program.hpp"

#include <filesystem>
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
    }
    if (!g_config_path.empty()) {
        const auto cf = std::filesystem::path(g_config_path) / "custom.el";
        (void)engine.eval("(progn (setq custom-file " + lisp_path(cf.string()) + ")"
                          " (with-demoted-errors \"custom.el: %S\" (load custom-file t t)))");
        // then init.el, before the command line's files are visited (Emacs's
        // order): modes it turns on (corfu, a theme, hooks) see those buffers open
        g_init_result = eemacs::core::read_init(g_config_path);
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
