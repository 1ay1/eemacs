// eemacs-tui — the interactive frame (UI demo).
//
//   ./build/bin/eemacs-tui
//
// Mouse: click/double/triple-click, drag to select, drag dividers and mode
// lines to resize, wheel (S-wheel: hscroll), right-click menus, hover.
// Keys: M-x · C-x (which-key) · C-x g · M-/ · F10 · C-c t · C-g · C-q.

#include <maya/host/run.hpp>

#include "demo/model.hpp"

namespace {

struct App {
    using Model = demo::Model;
    using Msg   = demo::Msg;
    using Cmd   = demo::Cmd;

    static Cmd init(Model& m) {
        m = demo::initial_model();
        return {};
    }

    static Cmd update(Model& m, demo::Key k)   { return demo::update(m, std::move(k)); }
    static Cmd update(Model& m, demo::Mouse e) { return demo::update(m, e); }
    static Cmd update(Model&, demo::Quit)      { return Cmd::quit(0); }

    static maya::Element view(const Model& m) { return demo::frame(m); }

    static std::optional<Msg> on(const Model&, const maya::KeyEvent& k)   { return demo::Key{k}; }
    static std::optional<Msg> on(const Model&, const maya::MouseEvent& e) { return demo::Mouse{e}; }
};

static_assert(maya::Program<App>);

} // namespace

int main() {
    return maya::run<App>({
        .title        = "eemacs",
        .mouse        = true,
        .hover_motion = true,   // hover highlights, menu tracking, help-echo
        .theme        = eemacs::tui::themes::fallback(),
    });
}
