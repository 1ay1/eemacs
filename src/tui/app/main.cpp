// eemacs-tui — the interactive frame (UI demo).
//
//   ./build/bin/eemacs-tui
//
// Mouse: click/double/triple-click, drag to select, drag dividers and mode
// lines to resize, wheel (S-wheel: hscroll), right-click menus, hover.
// Keys: M-x · C-x (which-key) · C-x g · M-/ · F10 · C-c t · C-g · C-q.

#include <filesystem>
#include <string>
#include <string_view>

#include <eemacs/office/office.hpp>
#include <maya/host/run.hpp>

#include "demo/commands.hpp"

#include <vector>

#include "live/app.hpp"

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/startup.hpp>
#endif

namespace {

bool g_first_run = true;       // ask "new to Emacs / know Emacs" when nothing is saved
bool g_start_emacs = false;    // --emacs: start in Emacs Mode
bool g_start_beginner = false; // --beginner: start in the beginner setup
std::string g_config;          // the config folder (custom.el, init.el); empty with --no-config

struct App {
    using Model = demo::Model;
    using Msg   = demo::Msg;
    using Cmd   = demo::Cmd;

    static Cmd init(Model& m) {
        m = demo::initial_model();
        const bool saved = demo::load_settings(m, g_config);
        if (g_start_emacs) demo::set_profile(m, demo::Profile::emacs);
        if (g_start_beginner) demo::set_profile(m, demo::Profile::beginner);
        if (g_first_run && !saved) m.overlay = demo::overlay::Onboarding{};
        return {};
    }

    // after every key or click, save the settings if one changed
    static Cmd update(Model& m, demo::Key k) {
        Cmd c = demo::update(m, std::move(k));
        demo::persist_settings(m, g_config);
        return c;
    }
    static Cmd update(Model& m, demo::Mouse e) {
        Cmd c = demo::update(m, e);
        demo::persist_settings(m, g_config);
        return c;
    }
    static Cmd update(Model& m, demo::HoverFire h) { return demo::update(m, h); }
    static Cmd update(Model& m, demo::Paste p) {
        Cmd c = demo::update(m, p);
        demo::persist_settings(m, g_config);
        return c;
    }
    static Cmd update(Model&, demo::Quit)      { return Cmd::quit(0); }

    static maya::Element view(const Model& m) { return demo::frame(m); }

    static std::optional<Msg> on(const Model&, const maya::KeyEvent& k)   { return demo::Key{k}; }
    static std::optional<Msg> on(const Model&, const maya::MouseEvent& e) { return demo::Mouse{e}; }
    static std::optional<Msg> on(const Model&, const maya::PasteEvent& e) { return demo::Paste{e.content}; }
};

static_assert(maya::Program<App>);

} // namespace

int main(int argc, char** argv) {
    if (argc > 2 && argv[1] == eemacs::media::kChild) return eemacs::media::child(argc, argv);   // (plays one film or song for a window)
    if (const auto rc = eemacs::office::child(argc, argv)) return *rc;   // `--document FILE CACHE`: one document as Markdown
#if EEMACS_HAVE_ELISP
    eemacs::elisp::LispScope lisp;   // Lisp stops before statics die
    // the package installer's child: Lisp only, no terminal
    if (auto rc = eemacs::elisp::run_gnu_batch(argc, argv)) return *rc;   // `eemacs --batch`: a package's child process
    eemacs::elisp::preload_commands({});
    if (auto rc = eemacs::elisp::run_batch(argc, argv)) return *rc;
#endif
    // a saved setup answers the first-run question; --emacs / --beginner pick
    // one for this launch; --no-config reads and writes nothing
    g_config = eemacs::core::config_dir().string();
    eemacs::tui::g_caret.own = true;   // a terminal: its cursor is the caret
    std::filesystem::path emacs_init = eemacs::core::emacs_init_file();
    std::vector<std::string> args;   // folders and files to open
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--emacs" || a == "--beginner") g_first_run = false;
        if (a == "--emacs") g_start_emacs = true;
        if (a == "--beginner") g_start_beginner = true;
        if (a == "--no-config") g_config.clear(), emacs_init.clear();
        if (!a.starts_with("--")) args.emplace_back(a);
    }
#if EEMACS_HAVE_ELISP
    // the real editor: GNU's startup in the engine, the frame draws it
    if (auto started = eemacs::elisp::start({.args = args, .config = g_config, .emacs_init = emacs_init,
                                             .force_emacs = g_start_emacs, .force_beginner = g_start_beginner,
                                             .faces_lisp = live::faces_lisp()})) {
        live::g_project = std::move(started->project);
        live::g_engine = &eemacs::elisp::engine().link();
        demo::g_tell_lisp = [](const std::string& form) { if (live::g_engine) live::g_engine->post(form); };
        struct Quiet { ~Quiet() { live::media_end(); } } const quiet;   // (players write down where they were)
        return maya::run<live::App>({
            .title        = "eemacs",
            .mouse        = true,
            .hover_motion = true,   // a card for the word the pointer rests on
            .theme        = eemacs::tui::themes::fallback(),
        });
    }
#endif
    // no Emacs Lisp: the UI demo
    return maya::run<App>({
        .title        = "eemacs",
        .mouse        = true,
        .hover_motion = true,   // hover highlights, menu tracking, help-echo
        .theme        = eemacs::tui::themes::fallback(),
    });
}
