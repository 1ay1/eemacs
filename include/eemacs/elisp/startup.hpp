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

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/faces_setup.hpp>
#include <eemacs/core/own_program.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/core/remote.hpp>

#include <eemacs/elisp/elisp.hpp>
#include <eemacs/elisp/engine.hpp>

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

/// What a frontend's commands are called in Lisp, and the ⌘ keys: the same at
/// every start, so in the snapshot, if this is said before anything asks for
/// the engine (main's first lines: a --batch-eval is to share the snapshot).
/// OWN is what the frontend itself runs (StartOptions::frontend_commands).
inline void preload_commands(std::span<const core::Command> own) {
    g_preload_lisp = core::cmd_keys_lisp() + core::command_titles_lisp(own);
}

/// `PROGRAM --batch-eval FORM`: this program as a headless Lisp process — no
/// window, no config — that evaluates FORM and exits 0, or prints the error
/// and exits 1. The package installer runs one per install, so a download
/// never holds up the editor's own Lisp.
[[nodiscard]] inline std::optional<int> run_batch(int argc, char** argv) {
    if (argc < 3 || std::string_view(argv[1]) != "--batch-eval") return std::nullopt;
    g_headless = true;
    auto& e = engine();
    if (!e.ok()) { std::fprintf(stderr, "eemacs: no Emacs Lisp to run\n"); return 1; }
    // (nobody is there: a question reads the standard input and fails at its end, as in `emacs --batch',
    // instead of a prompt waiting for ever; messages go to the standard error)
    (void)e.eval("(setq noninteractive t)");
    bool ok = false;
    const auto out = e.eval(argv[2], &ok);
    std::fprintf(ok ? stdout : stderr, "%s\n", out.c_str());
    return ok ? 0 : 1;
}

/// This program as the package installer starts it: (PROGRAM "--batch-eval").
[[nodiscard]] inline std::string installer_lisp() {
    const auto self = core::own_program();
    return self.empty() ? "nil" : "(list " + lisp_str(self) + " \"--batch-eval\")";
}

struct StartOptions {
    std::vector<std::string> args;          // folders and files asked for
    std::string              config;        // ~/.config/eemacs (custom.el, init.el); empty: none
    std::filesystem::path    emacs_init;    // a GNU init file (core::emacs_init_file()); empty: none
    bool                     force_emacs = false, force_beginner = false;   // --emacs / --beginner
    std::string              faces_lisp;    // the frontend's colour display + theme path setup
    bool                     welcome = true;   // nothing opened: the start page
    std::vector<core::Command> frontend_commands;   // what the frontend itself runs
    /// Wait for the whole project tree. False: a folder too big to read while
    /// Lisp starts (a home folder) comes back with its top level only, for a
    /// frontend that reads the rest once its window is up.
    bool                     whole_tree = true;
};

struct Started {
    core::InitResult                        init;
    std::shared_ptr<const core::Project>    project;
    bool                                    beginner = true;   // the profile start() put Lisp in
};

/// The project's commonest kinds of file, as ("x.cpp" "x.py"): what
/// eemacs--warm-up prepares for.
[[nodiscard]] inline std::string common_files_lisp(const core::Project& p) {
    std::map<std::string, int, std::less<>> count;
    for (const auto& n : p.tree())
        if (const auto dot = n.name.rfind('.'); !n.dir && dot != std::string_view::npos && dot > 0) ++count[std::string(n.name.substr(dot))];
    std::vector<std::pair<int, std::string>> top;
    for (const auto& [ext, k] : count) top.emplace_back(k, ext);
    std::ranges::sort(top, std::greater<>());
    std::string list = "(list";
    for (std::size_t i = 0; i < top.size() && i < 4; ++i) list += " " + lisp_str("x" + top[i].second);
    return list + ")";
}

/// Start the backend as GNU Emacs starts. nullopt if there is no Emacs Lisp
/// (no Emacs install for elispp to load).
[[nodiscard]] inline std::optional<Started> start(const StartOptions& o) {
    // MAYAG_STARTUP=1: where the time before the window goes (ms since here)
    const auto t0 = std::chrono::steady_clock::now();
    const bool timed = [] { const char* v = std::getenv("MAYAG_STARTUP"); return v && *v && *v != '0'; }();
    const auto mark = [&](const char* what) {
        if (timed) std::fprintf(stderr, "eemacs: startup %8.1f ms  %s\n",
                                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), what);
    };
    install();   // init.el runs in the engine, before the frame
    auto& e = engine();
    mark("engine made");
    // the project: a folder given, else the repository the first file is in,
    // else where we were started. Its tree is read while Lisp starts.
    std::filesystem::path where = std::filesystem::current_path();
    std::vector<std::string> files, args, far;   // far: "ssh://me@box/src", "/ssh:me@box:/src/a.c"
    for (const auto& a : o.args) (a.starts_with("ssh://") || core::remote::place(a) ? far : args).push_back(a);
    for (const auto& a : args) {
        std::error_code ec;
        if (std::filesystem::is_directory(a, ec)) where = a;
        else files.push_back(a);
    }
    if (!files.empty() && args.size() == files.size()) where = files.front();
    const auto root = core::Project::root_of(where);
    std::packaged_task<std::shared_ptr<const core::Project>()> scan(
        [root] { return std::make_shared<const core::Project>(core::Project::scan(root)); });
    auto tree = scan.get_future();
    std::thread(std::move(scan)).detach();   // nothing waits for a scan that isn't wanted any more
    if (!e.ok()) return std::nullopt;
    mark("engine ok");
    Started out;
    if (const auto commands = core::cmd_keys_lisp() + core::command_titles_lisp(o.frontend_commands); commands != g_preload_lisp)
        (void)e.eval("(progn " + commands + ")");
    if (!o.faces_lisp.empty()) (void)e.eval(o.faces_lisp);
    {
        std::string list = "(list";
        for (const auto& a : args) list += " " + lisp_str(a);
        (void)e.eval("(eemacs--before-init " + list + "))");
        (void)e.eval("(setq eemacs--installer " + installer_lisp() + " eemacs--self (car eemacs--installer))");
    }
    mark("keys, titles, faces, before-init");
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
            // eemacs's own setup: what the Extensions page installed is loadable from here on
            (void)e.eval("(when (fboundp 'eemacs-ext--activate) (eemacs-ext--activate))");
            out.init = core::read_init(o.config);
        }
    }
    mark("custom.el, init");
    (void)e.eval("(eemacs--after-init)");
    mark("after-init");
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
    mark("profile");
    {   // the user's own shortcuts, for the menus (later ones come as "keys ...": eemacs-shortcuts.el)
        const std::string said = e.eval("(eemacs--shortcuts-spec)");
        std::string spec;
        for (std::size_t i = 1; i + 1 < said.size(); ++i) spec += said[i] == '\\' ? said[++i] : said[i];   // (as Lisp prints a string)
        core::set_own_keys(spec);
    }
    (void)e.eval("(setq default-directory " + lisp_str(root.string() + "/") + " eemacs--session-root default-directory)");
    for (const auto& f : files) {
        bool ok = true;
        // (nothing can be asked before there is a window to answer in: a file with a question is opened once there is)
        const std::string open = "(find-file " + lisp_str(std::filesystem::absolute(f).string()) + ")";
        const std::string said = e.eval("(condition-case nil (let ((inhibit-interaction t)) " + open + ") (inhibited-interaction (run-with-timer 0.2 nil (lambda () " + open + "))))", &ok);
        if (!ok) std::fprintf(stderr, "eemacs: %s: %s\n", f.c_str(), said.c_str());   // (a file asked for and not shown: say why)
    }
    mark("files opened");
    const auto cfg = o.config.empty() ? std::string("/tmp/eemacs-no-config") : o.config;
    std::error_code ec;
    std::filesystem::create_directories(cfg, ec);
    (void)e.eval("(eemacs-start " + lisp_str(cfg) + (o.welcome ? " t)" : " nil)"));
    mark("eemacs-start");
    out.project = o.whole_tree || tree.wait_for(std::chrono::seconds(0)) == std::future_status::ready
                      ? tree.get()
                      : std::make_shared<const core::Project>(core::Project::scan(root, 200000, 1));
    e.post("(eemacs--warm-up " + common_files_lisp(*out.project) + ")");
    // (connecting may ask for a password: the window has to be there to ask in)
    if (!far.empty()) e.post("(run-with-timer 0.05 nil #'eemacs-remote-open " + lisp_str(far.front()) + ")");
    mark("project");
    e.wait_idle();
    mark("idle");
    return out;
}

} // namespace eemacs::elisp
