// eemacs-tui-snap — render the frame headlessly, for review and CI.
//
//   eemacs-tui-snap [WIDTH] [HEIGHT] [SCENE] [--ansi]
//
// SCENE: base | mx | buffers | menu | context | corfu | whichkey | magit |
//        help | split | select | all (prints every scene)
//
// The frame is rendered twice per scene: the first pass populates maya's
// hit registry, which is what popup anchors resolve against — exactly the
// "last frame" a live program sees.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include <maya/dsl.hpp>
#include <maya/print.hpp>

#include "demo/reduce.hpp"

namespace {

using namespace demo;

void scene(Model& m, std::string_view name) {
    if (name == "mx") {
        open_minibuffer(m, Reading::command);
        m.minibuffer->input = "win";
        m.minibuffer->cursor = 3;
        m.minibuffer->selected = 1;
    } else if (name == "buffers") {
        open_minibuffer(m, Reading::buffer);
    } else if (name == "menu") {
        m.open_menu = MenuId{2};
        m.menu_sel = 2;
    } else if (name == "context") {
        m.overlay = overlay::Context{{30, 14}};
    } else if (name == "treemenu") {
        m.overlay = overlay::TreeMenu{{14, 11}, 8, 2};   // gutter.cpp, "Open to the Side" selected
    } else if (name == "corfu") {
        m.overlay = overlay::Corfu{WindowId{1}, 1, 0};
    } else if (name == "whichkey") {
        m.keys = "C-x-";
        m.overlay = overlay::WhichKey{"C-x"};
    } else if (name == "magit") {
        m.overlay = overlay::Magit{};
    } else if (name == "help") {
        m.overlay = overlay::Help{{60, 22}, "Git: main", {"mouse-1: magit-dispatch"}};
    } else if (name == "split") {
        (void)run(m, Command::split_below);
    } else if (name == "quickopen") {
        (void)run(m, Command::quick_open);
        m.minibuffer->input = "tac";
        m.minibuffer->cursor = 3;
    } else if (name == "welcome-click") {
        // the start page's Quick Open row, as a click would run it
        m.selected = WindowId{2};
        (void)run(m, welcome_commands()[1]);
    } else if (name == "settings" || name == "settings-emacs") {
        if (name == "settings-emacs") set_profile(m, Profile::emacs);
        else m.selected = WindowId{2};
        (void)run(m, Command::settings);
        apply_setting(m, 1, 1);   // Line numbers: Absolute
    } else if (name == "onboarding") {
        m.overlay = overlay::Onboarding{0};
    } else if (name == "emacs") {
        set_profile(m, Profile::emacs);
    } else if (name == "emacs-mx") {
        set_profile(m, Profile::emacs);
        open_minibuffer(m, Reading::command);
        m.minibuffer->input = "win";
        m.minibuffer->cursor = 3;
    } else if (name == "select") {
        if (Window* w = selected_window(m)) {
            w->vp.mark = Pos{24, 4};
            w->vp.point = Pos{27, 30};
        }
    }
}

void render(const Model& m, int w, int h, bool ansi) {
    const auto root = [&] {
        using namespace maya::dsl;
        return (box()(demo::frame(m).build()) | width(w) | height(h)).build();
    };
    (void)maya::render_to_string(root(), w);   // pass 1: populate hit rects
    const auto out = ansi ? maya::render_to_string_ansi(root(), w) : maya::render_to_string(root(), w);
    std::fwrite(out.data(), 1, out.size(), stdout);
    std::fputc('\n', stdout);
}

} // namespace

int main(int argc, char** argv) {
    const int w = argc > 1 ? std::atoi(argv[1]) : 120;
    const int h = argc > 2 ? std::atoi(argv[2]) : 36;
    const std::string_view name = argc > 3 ? argv[3] : "base";
    bool ansi = false;
    for (int i = 1; i < argc; ++i) ansi |= std::strcmp(argv[i], "--ansi") == 0;

    constexpr std::string_view kAll[] = {"base", "select", "mx", "buffers", "menu", "context", "treemenu",
                                          "corfu", "whichkey", "magit", "help", "split", "emacs",
                                          "emacs-mx", "quickopen", "welcome-click", "settings", "settings-emacs", "onboarding"};
    for (const auto s : kAll) {
        if (name != "all" && name != s) continue;
        Model m = initial_model();
        scene(m, s);
        if (name == "all") std::printf("\n=== %.*s ===\n", static_cast<int>(s.size()), s.data());
        render(m, w, h, ansi);
    }
    return 0;
}
