// eemacs — the editor, as one command (launch.hpp): a window on the GPU, or
// the terminal editor with -nw / without a display.
//
//   eemacs [FOLDER | FILE...]   open a project / files
//   eemacs -nw [...]            the same in this terminal (eemacs-tui)
//   eemacs --bench              the widget bench: every widget on sample
//                               buffers, no Lisp (for widget work)
//
// elispp is the backend of everything (VISION.md): every buffer, window and
// key is Lisp's, so C-x C-f opens real files, C-x C-s writes them, and
// init.el's bindings are the editor's. The window is redisplay and input.

#include "editor/start.hpp"
#include "launch.hpp"

#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    // before Lisp's thread exists: these exec or fork
    if (const auto rc = eemacs::app::launch::dispatch(argc, argv)) return *rc;
    if (const auto rc = eemacs::app::launch::detach(argc, argv)) return *rc;
#if EEMACS_HAVE_ELISP
    // Lisp stops before main returns: static destructors must never run under
    // the Lisp thread (statics it initialized are destroyed before atexit hooks)
    eemacs::elisp::LispScope lisp;
#endif
    // `--batch-eval FORM`: a headless Lisp child (the package installer's)
    if (const auto rc = eemacs::app::run_batch(argc, argv)) return *rc;
    // A first launch asks "new to Emacs / know Emacs"; the answer and every
    // setting are kept in ~/.config/eemacs/custom.el (Customize's format),
    // and ~/.config/eemacs/init.el — your own Lisp — loads after it and wins.
    // `--emacs` / `--beginner` pick a setup for this launch; `--no-config`
    // reads and writes nothing.
    eemacs::app::g_first_run = true;
    eemacs::app::g_config_path = eemacs::core::config_dir().string();
    // an Emacs user's own config (~/.emacs.d/init.el...): loaded when eemacs
    // has no init.el of its own and the profile is Emacs
    eemacs::app::g_emacs_init = eemacs::core::emacs_init_file();
    bool bench = false;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--emacs" || a == "--beginner") eemacs::app::g_first_run = false;
        if (a == "--emacs") eemacs::app::g_start_emacs = true;
        if (a == "--beginner") eemacs::app::g_start_beginner = true;
        if (a == "--no-config") eemacs::app::g_config_path.clear(), eemacs::app::g_emacs_init.clear();
        if (a == "--bench") bench = true;
        if (!a.starts_with("--")) args.emplace_back(a);
    }
    // never a fake editor: without its backend eemacs says so and stops
    if (!bench && !eemacs::app::start_backend(args)) {
        std::fprintf(stderr,
                     "eemacs: no Emacs Lisp to run. eemacs runs Emacs's own Lisp (elispp) and needs an\n"
                     "Emacs install's lisp/ tree: install Emacs, or point ELISPP_EMACS_DIR at one\n"
                     "(e.g. /usr/share/emacs/31.1). `eemacs --bench` shows the widgets without it.\n");
        return 1;
    }
    mayag::AppConfig cfg;
    cfg.title = "eemacs";
    cfg.size  = {1440, 900};
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    cfg.fonts = eemacs::app::fonts();
    eemacs::app::launch::started();
    return mayag::run<eemacs::app::App>(std::move(cfg));
}
