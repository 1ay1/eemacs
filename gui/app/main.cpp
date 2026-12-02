// eemacs-gui — the eemacs editor window, on the GPU.
//
//   eemacs-gui [FOLDER | FILE...]   open a project / files
//   eemacs-gui --bench              the widget bench: every widget on sample
//                                   buffers, no Lisp (for widget work)
//
// elispp is the backend of everything (VISION.md): every buffer, window and
// key is Lisp's, so C-x C-f opens real files, C-x C-s writes them, and
// init.el's bindings are the editor's. The window is redisplay and input.

#include "editor/program.hpp"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/elisp.hpp>
#include <eemacs/elisp/engine.hpp>
#endif

namespace {

/// A path as a Lisp string literal.
[[nodiscard]] std::string lisp_path(const std::string& path) {
    std::string s = "\"";
    for (const char c : path) {
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

/// Start the backend: ⌘ keys, the project, the files asked for. False if
/// there is no Emacs Lisp to run (no Emacs install for elispp to load).
bool start_backend(const std::vector<std::string>& args) {
#if EEMACS_HAVE_ELISP
    eemacs::elisp::install();   // init.el runs in the engine, before the frame
    auto& engine = eemacs::elisp::engine();
    if (!engine.ok()) return false;
    // ⌘S, ⌘P, ⌘Z… as Lisp bindings (s- keys), like GNU Emacs on a Mac
    (void)engine.eval(eemacs::core::cmd_keys_lisp());
    // a colour display with eemacs's themes as deftheme files, before init.el
    (void)engine.eval(eemacs::app::faces_setup_lisp());
    // custom.el is Customize's file: options the Settings page saved apply
    // before init.el, which loads after it and wins (as in GNU Emacs)
    if (!eemacs::app::g_config_path.empty()) {
        const auto cf = std::filesystem::path(eemacs::app::g_config_path) / "custom.el";
        (void)engine.eval("(progn (setq custom-file " + lisp_path(cf.string()) + ")"
                          " (with-demoted-errors \"custom.el: %S\" (load custom-file t t)))");
    }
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
    eemacs::app::g_project = std::make_shared<const eemacs::core::Project>(eemacs::core::Project::scan(root));
    (void)engine.eval("(setq default-directory " + lisp_path(root.string() + "/") + ")");
    for (const auto& f : files)
        (void)engine.eval("(find-file " + lisp_path(std::filesystem::absolute(f).string()) + ")");
    // recent files kept with the config; nothing opened: the start page
    const auto cfg = eemacs::app::g_config_path.empty() ? std::string("/tmp/eemacs-no-config") : eemacs::app::g_config_path;
    std::error_code ec;
    std::filesystem::create_directories(cfg, ec);
    (void)engine.eval("(eemacs-start " + lisp_path(cfg) + " t)");
    engine.wait_idle();
    eemacs::app::g_engine = &engine.link();
    return true;
#else
    (void)args;
    return false;
#endif
}

} // namespace

int main(int argc, char** argv) {
#if EEMACS_HAVE_ELISP
    // Lisp stops before main returns: static destructors must never run under
    // the Lisp thread (statics it initialized are destroyed before atexit hooks)
    struct StopLisp { ~StopLisp() { eemacs::elisp::shutdown_engine(); } } stop_lisp;
#endif
    // A first launch asks "new to Emacs / know Emacs"; the answer and every
    // setting are kept in ~/.config/eemacs/custom.el (Customize's format),
    // and ~/.config/eemacs/init.el — your own Lisp — loads after it and wins.
    // `--emacs` / `--beginner` pick a setup for this launch; `--no-config`
    // reads and writes nothing.
    eemacs::app::g_first_run = true;
    eemacs::app::g_config_path = eemacs::core::config_dir().string();
    bool bench = false;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--emacs" || a == "--beginner") eemacs::app::g_first_run = false;
        if (a == "--emacs") eemacs::app::g_start_emacs = true;
        if (a == "--beginner") eemacs::app::g_start_beginner = true;
        if (a == "--no-config") eemacs::app::g_config_path.clear();
        if (a == "--bench") bench = true;
        if (!a.starts_with("--")) args.emplace_back(a);
    }
    // never a fake editor: without its backend eemacs says so and stops
    if (!bench && !start_backend(args)) {
        std::fprintf(stderr,
                     "eemacs: no Emacs Lisp to run. eemacs runs Emacs's own Lisp (elispp) and needs an\n"
                     "Emacs install's lisp/ tree: install Emacs, or point ELISPP_EMACS_DIR at one\n"
                     "(e.g. /usr/share/emacs/31.1). `eemacs-gui --bench` shows the widgets without it.\n");
        return 1;
    }
    mayag::AppConfig cfg;
    cfg.title = "eemacs";
    cfg.size  = {1440, 900};
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    cfg.fonts = eemacs::app::fonts();
    return mayag::run<eemacs::app::App>(std::move(cfg));
}
