// eemacs-gui — the interactive frame (UI demo), on the GPU.
//
//   ./build/bin/eemacs-gui
//
// Mouse: click/double/triple-click, drag to select, drag dividers and mode
// lines to resize, wheel (pixel-precise), right-click menus, hover feedback.
// Keys: M-x · C-x (which-key) · C-x g · M-/ · F10 · C-c t · C-g · C-q.

#include "demo/program.hpp"

int main(int argc, char** argv) {
    // A real launch asks "new to Emacs / know Emacs"; `--emacs` / `--beginner` skip it.
    demo::g_first_run = true;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--emacs" || a == "--beginner") demo::g_first_run = false;
        if (a == "--emacs") demo::g_start_emacs = true;
    }
    mayag::AppConfig cfg;
    cfg.title = "eemacs";
    cfg.size  = {1440, 900};
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    cfg.fonts = demo::fonts();
    return mayag::run<demo::App>(std::move(cfg));
}
