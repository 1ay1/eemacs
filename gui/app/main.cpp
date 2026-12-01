// eemacs-gui — the interactive frame (UI demo), on the GPU.
//
//   ./build/bin/eemacs-gui
//
// Mouse: click/double/triple-click, drag to select, drag dividers and mode
// lines to resize, wheel (pixel-precise), right-click menus, hover feedback.
// Keys: M-x · C-x (which-key) · C-x g · M-/ · F10 · C-c t · C-g · C-q.

#include "demo/program.hpp"

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/elisp.hpp>
#endif

int main(int argc, char** argv) {
#if EEMACS_HAVE_ELISP
    eemacs::elisp::install();   // init.el is run, not just scanned
#endif
    // A first launch asks "new to Emacs / know Emacs"; the answer and every
    // setting are kept in ~/.config/eemacs/custom.el (Customize's format),
    // and ~/.config/eemacs/init.el — your own Lisp — loads after it and wins.
    // `--emacs` / `--beginner` pick a setup for this launch; `--no-config`
    // reads and writes nothing.
    demo::g_first_run = true;
    demo::g_config_path = eemacs::core::config_dir().string();
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--emacs" || a == "--beginner") demo::g_first_run = false;
        if (a == "--emacs") demo::g_start_emacs = true;
        if (a == "--beginner") demo::g_start_beginner = true;
        if (a == "--no-config") demo::g_config_path.clear();
    }
    mayag::AppConfig cfg;
    cfg.title = "eemacs";
    cfg.size  = {1440, 900};
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    cfg.fonts = demo::fonts();
    return mayag::run<demo::App>(std::move(cfg));
}
