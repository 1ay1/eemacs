#pragma once
// eemacs::elisp — starting the backend exactly as GNU Emacs starts, for any
// frontend. Header-only: only executables link the engine (eemacs_link_elisp).
//
//   1. ⌘ keys (s- bindings) and a colour display with the frontend's themes
//   2. command-line-args, after-init-time nil, the package installer
//   3. custom.el (Customize's file), then early-init.el + package activation
//      + init.el — eemacs's own, or an Emacs user's GNU config
//   4. after-init-hook, the project's default-directory, the files asked for
//   5. eemacs-start: recentf, initial-buffer-choice, emacs-startup-hook,
//      window-setup-hook, queued package installs

#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/faces_setup.hpp>
#include <eemacs/core/project.hpp>

#include "elisp.hpp"
#include "engine.hpp"

namespace eemacs::elisp {

/// Put one at the top of every main() that may start the engine: Lisp stops
/// (kill-emacs, the Lisp thread joined) before main returns, because static
/// destructors must never run under the Lisp thread — kill-emacs-hook would
/// touch statics (the regexp cache) that are already gone.
struct LispScope {
    LispScope() = default;
    LispScope(const LispScope&) = delete;
    LispScope& operator=(const LispScope&) = delete;
    ~LispScope() { shutdown_engine(); }
};

/// A path (or any text) as a Lisp string literal.
[[nodiscard]] inline std::string lisp_str(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

using core::faces_setup_lisp;
using core::theme_dir;

/// `PROGRAM --batch-eval FORM`: this program as a headless Lisp process — no
/// window, no config — that evaluates FORM and exits 0, or prints the error
/// and exits 1. The package installer runs one per install, so a download
/// never holds up the editor's own Lisp.
[[nodiscard]] inline std::optional<int> run_batch(int argc, char** argv) {
    if (argc < 3 || std::string_view(argv[1]) != "--batch-eval") return std::nullopt;
    auto& e = engine();
    if (!e.ok()) { std::fprintf(stderr, "eemacs: no Emacs Lisp to run\n"); return 1; }
    bool ok = false;
    const auto out = e.eval(argv[2], &ok);
    std::fprintf(ok ? stdout : stderr, "%s\n", out.c_str());
    return ok ? 0 : 1;
}

/// This program as the package installer starts it: (PROGRAM "--batch-eval").
[[nodiscard]] inline std::string installer_lisp() {
    std::error_code ec;
    const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec || self.empty()) return "nil";
    return "(list " + lisp_str(self.string()) + " \"--batch-eval\")";
}

struct StartOptions {
    std::vector<std::string> args;          // folders and files asked for
    std::string              config;        // ~/.config/eemacs (custom.el, init.el); empty: none
    std::filesystem::path    emacs_init;    // a GNU init file (core::emacs_init_file()); empty: none
    bool                     force_emacs = false, force_beginner = false;   // --emacs / --beginner
    std::string              faces_lisp;    // the frontend's colour display + theme path setup
    bool                     welcome = true;   // nothing opened: the start page
};

struct Started {
    core::InitResult                        init;
    std::shared_ptr<const core::Project>    project;
    bool                                    beginner = true;   // the profile start() put Lisp in
};

/// Start the backend as GNU Emacs starts. nullopt if there is no Emacs Lisp
/// (no Emacs install for elispp to load).
[[nodiscard]] inline std::optional<Started> start(const StartOptions& o) {
    install();   // init.el runs in the engine, before the frame
    auto& e = engine();
    if (!e.ok()) return std::nullopt;
    Started out;
    (void)e.eval(core::cmd_keys_lisp());
    (void)e.eval(core::command_titles_lisp());
    if (!o.faces_lisp.empty()) (void)e.eval(o.faces_lisp);
    {
        std::string list = "(list";
        for (const auto& a : o.args) list += " " + lisp_str(a);
        (void)e.eval("(eemacs--before-init " + list + "))");
        (void)e.eval("(setq eemacs--installer " + installer_lisp() + ")");
    }
    if (!o.config.empty()) {
        const auto cf = std::filesystem::path(o.config) / "custom.el";
        (void)e.eval("(progn (setq custom-file " + lisp_str(cf.string()) + ")"
                     " (with-demoted-errors \"custom.el: %S\" (load custom-file t t)))");
        // init.el, before the command line's files are visited (Emacs's order).
        // An Emacs user without an eemacs init.el gets their GNU Emacs one.
        std::error_code ec;
        const bool own = std::filesystem::exists(std::filesystem::path(o.config) / "init.el", ec);
        const bool emacs_profile = o.force_emacs ||
            (!o.force_beginner && core::load_custom(o.config).get("eemacs-profile") == "'emacs");
        if (!own && emacs_profile && !o.emacs_init.empty()) {
            (void)e.eval("(eemacs--gnu-pre-init " + lisp_str(o.emacs_init.string()) + ")");
            out.init = core::read_init_file(o.emacs_init);
        } else {
            out.init = core::read_init(o.config);
        }
    }
    (void)e.eval("(eemacs--after-init)");
    // the profile, for every frontend alike: --beginner / --emacs, else the
    // one saved (custom.el), else Emacs Mode for someone who has a GNU init
    // file and the beginner setup for everyone else. Set before files open, so
    // the first file already behaves (keys, quiet messages, language name).
    {
        const auto saved = o.config.empty() ? std::string() : core::load_custom(o.config).get("eemacs-profile");
        std::error_code ec;
        out.beginner = o.force_beginner ? true
                     : o.force_emacs   ? false
                     : saved == "'emacs" ? false
                     : saved == "'beginner" ? true
                     : !(!o.emacs_init.empty() && std::filesystem::exists(o.emacs_init, ec));
        (void)e.eval(std::string("(eemacs-set-profile '") + (out.beginner ? "beginner" : "emacs") +
                     " (if (eq system-type 'darwin) 'mac 'pc))");
    }
    // the project: a folder given, else the repository the first file is in,
    // else where we were started
    std::filesystem::path where = std::filesystem::current_path();
    std::vector<std::string> files;
    for (const auto& a : o.args) {
        std::error_code ec;
        if (std::filesystem::is_directory(a, ec)) where = a;
        else files.push_back(a);
    }
    if (!files.empty() && o.args.size() == files.size()) where = files.front();
    const auto root = core::Project::root_of(where);
    out.project = std::make_shared<const core::Project>(core::Project::scan(root));
    (void)e.eval("(setq default-directory " + lisp_str(root.string() + "/") + ")");
    for (const auto& f : files)
        (void)e.eval("(find-file " + lisp_str(std::filesystem::absolute(f).string()) + ")");
    const auto cfg = o.config.empty() ? std::string("/tmp/eemacs-no-config") : o.config;
    std::error_code ec;
    std::filesystem::create_directories(cfg, ec);
    (void)e.eval("(eemacs-start " + lisp_str(cfg) + (o.welcome ? " t)" : " nil)"));
    e.wait_idle();
    return out;
}

} // namespace eemacs::elisp
