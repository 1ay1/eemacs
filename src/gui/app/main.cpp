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

#include "editor/pdf.hpp"
#include "editor/previews.hpp"
#include "editor/start.hpp"

#include <eemacs/media/player.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/own_program.hpp>
#include <eemacs/office/office.hpp>
#include "editor/web_canvas.hpp"
#include "editor/web_fonts.hpp"
#include "editor/web_net.hpp"
#include "launch.hpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <future>
#include <string>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    // before Lisp's thread exists: these exec or fork (so nothing before them
    // may start a thread: not even a startup mark, which writes from one)
#if EEMACS_HAVE_ELISP
    if (const auto rc = eemacs::elisp::run_gnu_batch(argc, argv)) return *rc;   // `eemacs --batch`: a package's child process
#endif
    if (argc == 3 && std::string_view(argv[1]) == "--pdf-pages") return eemacs::app::pdf::child(argv[2]);   // (reads one PDF for a window)
    if (argc == 2 && std::string_view(argv[1]) == eemacs::app::web_net::kChild) return eemacs::app::web_net::child();   // (keeps a browser tab's connections)
    if (argc > 2 && argv[1] == eemacs::media::kChild) return eemacs::media::child(argc, argv);   // (plays one film or song for a window)
    if (const auto rc = eemacs::office::child(argc, argv)) return *rc;   // `--document FILE CACHE`: one document as Markdown
    if (const auto rc = eemacs::app::launch::dispatch(argc, argv)) return *rc;
    if (const auto rc = eemacs::app::launch::detach(argc, argv)) return *rc;
    mayag::startup::mark("main");
#if EEMACS_HAVE_ELISP
    // Lisp stops before main returns: static destructors must never run under
    // the Lisp thread (statics it initialized are destroyed before atexit hooks)
    eemacs::elisp::LispScope lisp;
#endif
    // `--batch-eval FORM`: a headless Lisp child (the package installer's)
    eemacs::elisp::g_text_metrics = &eemacs::app::web_text_metrics;
    eemacs::elisp::g_canvas = &eemacs::app::web_canvas;
    eemacs::elisp::g_unpack_font = &eemacs::app::web_unpack_font;
    eemacs::elisp::g_web_net = eemacs::app::web_net::program();
    eemacs::elisp::g_text_width = &eemacs::app::web_text_width;   // (a browser tab is this program, run with --batch-eval)
    eemacs::app::preload();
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
    // the GPU needs nothing from Lisp: ready by the time it is (and the fonts,
    // which mayag loads while it opens the window), unless the first picture is
    // shown without it
    mayag::gpu_prestart(/*cpu_first=*/true);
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
    // never a fake editor: without its backend eemacs says so and stops.
    // Lisp starts on a thread of its own while this one opens the window (the
    // connection, the surface, the swapchain): neither needs the other, and
    // nothing is on screen until the first frame, which waits for both.
#if EEMACS_HAVE_ELISP
    if (!args.empty() && !eemacs::app::g_config_path.empty()) eemacs::elisp::prepare_for(args.back());
#endif
    eemacs::app::g_caret_blinks = true;
    eemacs::app::g_warm_allowed = true;
    eemacs::app::shell::g_allowed = true;   // the terminal panel's shells are the window's own
    std::future<bool> backend;
    if (!bench) backend = std::async(std::launch::async, [&args] { return eemacs::app::start_backend(args, /*whole_tree=*/false); });
    mayag::AppConfig cfg;
    cfg.title = "eemacs";
    cfg.size  = {1440, 900};
    cfg.cpu_first = true;
    cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
    cfg.font_loader = &eemacs::app::fonts;
    // Settings › Window opacity below Solid: the window is opened able to be seen
    // through (a desktop composes an opaque one faster, so only then)
    if (!eemacs::app::g_config_path.empty()) {
        const auto saved = eemacs::core::load_custom(eemacs::app::g_config_path);
        if (const auto v = saved.get("eemacs-window-opacity"); v && *v != "1.0")
            cfg.transparent = true;
        // ... and at once, in the background the first frame will have: Lisp is
        // still starting, and the desktop takes two refreshes to place a window
        cfg.map_early = true;
        if (const auto v = saved.get("eemacs-gui-theme")) {
            const auto i = eemacs::gui::themes::index_of(std::string_view(*v).substr(v->starts_with('\'') ? 1 : 0));
            if (i) cfg.theme = eemacs::gui::themes::at(*i).chrome;
            else cfg.map_early = false;   // (a colour we don't know would flash)
        }
    }
    if (!std::getenv("MAYAG_PHOTON"))   // its report is printed on the way out
        eemacs::app::g_exit = [] { std::fflush(nullptr); eemacs::app::launch::leaving(0); eemacs::app::shell::leave_all(); eemacs::app::pages_leave(); std::_Exit(0); };
    // the window is open: the program starts once Lisp is up too
    const auto ready = [&backend](const std::shared_ptr<mayag::typo::FontStack>&, const std::function<void()>& pump) -> std::monostate {
        while (backend.valid() && backend.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) pump();
        if (backend.valid() && !backend.get()) {
            std::fprintf(stderr,
                         "eemacs: no Emacs Lisp to run. eemacs runs Emacs's own Lisp (elispp) and needs an\n"
                         "Emacs install's lisp/ tree: install Emacs, or point ELISPP_EMACS_DIR at one\n"
                         "(e.g. /usr/share/emacs/31.1). `eemacs --bench` shows the widgets without it.\n");
            std::fflush(nullptr);
            std::_Exit(1);
        }
        mayag::startup::mark("backend started");
        // "New Window" and "Open Project" start this program again
        if (const auto self = eemacs::core::own_program(); !self.empty() && eemacs::app::g_engine)
            eemacs::app::g_engine->post("(setq eemacs-program " + eemacs::core::mouse::lisp_str(self) + ")");
        eemacs::app::launch::started();
        return {};
    };
    return mayag::run<eemacs::app::App>(std::move(cfg), ready);
}
