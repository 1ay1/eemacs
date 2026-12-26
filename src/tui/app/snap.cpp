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
#include <maya/core/hit.hpp>

#include "demo/reduce.hpp"
#include "live/live.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/startup.hpp>
#include <eemacs/elisp/scenes.hpp>
#endif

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
    } else if (name == "tabs") {   // C-x t 2, C-x t 2, C-x t 0: two tabs left, the echo says where
        const auto key = [&](char32_t ch, bool ctrl = false) {
            (void)update(m, Key{maya::KeyEvent{.key = maya::CharKey{ch}, .mods = {.ctrl = ctrl}}});
        };
        for (const char32_t last : {U'2', U'2', U'0'}) { key(U'x', true); key(U't'); key(last); }
        key(U'x', true); key(U'3');   // split the second tab: the first tab keeps its own layout
    } else if (name == "change-menu") {   // right-click on the mark beside render's changed signature
        m.overlay = overlay::ChangeMenu{{30, 6}, WindowId{1}, 22};
    } else if (name == "revert") {        // C-x v n on it: the old signature is back, its mark gone
        if (Window* w = find_window(m.tree.root, WindowId{1})) {
            m.selected = w->id;
            w->vp.point = {22, 0};
        }
        (void)run(m, Command::revert_change);
    } else if (name == "quit-prompt") {   // put a change back, then quit: the dialog asks first
        if (Window* w = find_window(m.tree.root, WindowId{1})) {
            m.selected = w->id;
            w->vp.point = {22, 0};
        }
        (void)run(m, Command::revert_change);
        (void)run(m, Command::quit);
    } else if (name == "whichkey-goto") {
        (void)update(m, Key{maya::KeyEvent{.key = maya::CharKey{U'g'}, .mods = {.alt = true}}});
    } else if (name == "filter-folder") {   // "tui/fr": tui's frame.cpp only, the folder letters lit
        (void)run(m, Command::filter_tree);
        for (const char ch : std::string_view("tui/fr"))
            (void)update(m, Key{maya::KeyEvent{.key = maya::CharKey{static_cast<char32_t>(ch)}}});
    } else if (name == "filter") {
        (void)run(m, Command::filter_tree);
        for (const char ch : std::string_view("tac"))
            (void)update(m, Key{maya::KeyEvent{.key = maya::CharKey{static_cast<char32_t>(ch)}}});
    } else if (name == "problems") {
        (void)run(m, Command::show_problems);
    } else if (name == "problems-emacs") {
        set_profile(m, Profile::emacs);
        (void)run(m, Command::show_problems);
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
    } else if (name == "settings" || name == "settings-emacs" || name == "settings-window") {
        if (name == "settings-emacs") set_profile(m, Profile::emacs);
        else m.selected = WindowId{2};
        (void)run(m, Command::settings);
        change_setting(m, eemacs::core::Setting::line_numbers, 1);   // Line numbers: Absolute
        show_settings_tab(m, name == "settings-window" ? 2 : 1);     // Window / Editor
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

[[nodiscard]] maya::Element root_of(const Model& m, int w, int h) {
    using namespace maya::dsl;
    return (box()(demo::frame(m).build()) | width(w) | height(h)).build();
}

/// "hover": rest the pointer on a word in the code window and let the
/// delay run out — the same mouse event and timer message a terminal sends.
/// `needle` finds the line; `into` is the column offset inside it.
void rest_pointer_on_word(Model& m, int w, int h, std::string_view needle, int into) {
    (void)maya::render_to_string(root_of(m, w, h), w);   // hit rects for the pointer
    const Window* win = find_window(m.tree.root, WindowId{1});
    const auto rect = maya::hit_rect(encode(target::TextArea{WindowId{1}}));
    if (!win || !rect) return;
    const Text& t = *win->vp.text;
    for (int r = 0; r < rect->h; ++r) {
        const int li = win->vp.top + r;
        const std::string_view line = t.line(li);
        const auto at = line.find(needle);
        if (at == std::string_view::npos) continue;
        const int col = col_count(line.substr(0, at)) + into;
        const int x = rect->x + display_width_to(line, col) - display_width_to(line, win->vp.hscroll);
        const maya::MouseEvent ev{maya::MouseButton::None, maya::MouseEventKind::Move,
                                  maya::Columns{x + 1}, maya::Rows{rect->y + r + 1}, {}};
        (void)demo::update(m, Mouse{ev});
        (void)demo::update(m, HoverFire{m.hover_seq});
        return;
    }
}

void render(Model& m, int w, int h, bool ansi, std::string_view name) {
    if (name == "hover-change") {   // rest on the gutter's change mark beside render's (changed) signature
        (void)maya::render_to_string(root_of(m, w, h), w);
        const Window* win = find_window(m.tree.root, WindowId{1});
        const auto g = maya::hit_rect(encode(target::Gutter{WindowId{1}}));
        if (win && g && 22 >= win->vp.top && 22 < win->vp.top + g->h) {
            const maya::MouseEvent ev{maya::MouseButton::None, maya::MouseEventKind::Move, maya::Columns{g->x + 1},
                                      maya::Rows{g->y + (22 - win->vp.top) + 1}, {}};
            (void)demo::update(m, Mouse{ev});
            (void)demo::update(m, HoverFire{m.hover_seq});
        }
    }
    if (name == "hover") rest_pointer_on_word(m, w, h, "TextArea::render", 12);   // inside "render"
    if (name == "hover-problem") rest_pointer_on_word(m, w, h, "return h(", 7);    // the undeclared h
    (void)maya::render_to_string(root_of(m, w, h), w);   // pass 1: populate hit rects
    const auto out = ansi ? maya::render_to_string_ansi(root_of(m, w, h), w) : maya::render_to_string(root_of(m, w, h), w);
    std::fwrite(out.data(), 1, out.size(), stdout);
    std::fputc('\n', stdout);
}

} // namespace

#if EEMACS_HAVE_ELISP
namespace {

/// The live frame as text, laid out twice (hit rects first), the engine told
/// the frame size, and redrawn once Lisp settled at that size.
std::string live_grid(live::Model& m, int w, int h) {
    auto& e = eemacs::elisp::engine();
    const auto draw = [&] {
        live::apply_snapshot(m, e.snapshot());
        const auto root = [&] {
            using namespace maya::dsl;
            return (box()(live::frame(m).build()) | width(w) | height(h)).build();
        };
        (void)maya::render_to_string(root(), w);   // hit rects
        live::sync_frame_size(m, w, h);
        e.wait_idle();
        live::apply_snapshot(m, e.snapshot());
        (void)maya::render_to_string(root(), w);
        return maya::render_to_string(root(), w);
    };
    (void)draw();
    return draw();
}

void write_file(const std::filesystem::path& p, const std::string& s) {
    std::ofstream(p) << s << '\n';
}

/// OUT W H startup [--config DIR] [--emacs-init FILE] [--keys K] [--type T] [--then K]
///                 [--wait MS] [--eval FORM] [--expect BUF] [--expect-eval FORM] [ARGS...]:
/// exactly what `eemacs-tui ARGS` starts, on a copy of DIR's config.
int startup(int argc, char** argv) {
    const std::filesystem::path out = argv[1];
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    std::string config, keys, text, then_keys, probe, expect, expect_eval;
    std::filesystem::path emacs_init;
    int wait_ms = 0;
    bool force_emacs = false, force_beginner = false;
    std::vector<std::string> args;
    for (int i = 5; i < argc; ++i) {
        const std::string_view a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "--config" && more) config = argv[++i];
        else if (a == "--keys" && more) keys = argv[++i];
        else if (a == "--type" && more) text = argv[++i];
        else if (a == "--then" && more) then_keys = argv[++i];
        else if (a == "--eval" && more) probe = argv[++i];
        else if (a == "--wait" && more) wait_ms = std::atoi(argv[++i]);
        else if (a == "--emacs-init" && more) emacs_init = std::filesystem::absolute(argv[++i]);
        else if (a == "--expect-eval" && more) expect_eval = argv[++i];
        else if (a == "--expect" && more) expect = argv[++i];
        else if (a == "--emacs") force_emacs = true;
        else if (a == "--beginner") force_beginner = true;
        else if (a == "--no-config") config.clear(), emacs_init.clear();
        else args.emplace_back(a);
    }
    std::filesystem::create_directories(out);
    const auto copy = std::filesystem::absolute(out / "config");
    std::filesystem::remove_all(copy);
    std::filesystem::create_directories(copy);
    if (!config.empty()) std::filesystem::copy(config, copy, std::filesystem::copy_options::recursive);
    auto started = eemacs::elisp::start({.args = args, .config = copy.string(), .emacs_init = emacs_init,
                                         .force_emacs = force_emacs, .force_beginner = force_beginner,
                                         .faces_lisp = eemacs::elisp::faces_setup_lisp()});
    if (!started) { std::printf("startup: skipped, no Emacs Lisp\n"); return 0; }
    live::g_project = std::move(started->project);
    live::g_engine = &eemacs::elisp::engine().link();
    auto& e = eemacs::elisp::engine();
    if (wait_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(wait_ms));   // timers
    live::Model m;
    write_file(out / "startup.txt", live_grid(m, w, h));
    if (!keys.empty() || !text.empty() || !then_keys.empty()) {
        if (!keys.empty()) e.wait_for(e.keys(keys));
        if (!text.empty()) e.wait_for(e.type(text));
        if (!then_keys.empty()) e.wait_for(e.keys(then_keys));
        write_file(out / "startup-keys.txt", live_grid(m, w, h));
    }
    const auto s = e.snapshot();
    std::printf("model: %s, windows:", m.snapshot ? "engine" : "NONE");
    for_each_window(m.tree, [](const Window& x) { std::printf(" [%s]", x.buffer.name.c_str()); });
    std::printf("\n");
    if (s && !s->echo.empty()) std::printf("echo: %s\n", s->echo.c_str());
    if (!probe.empty()) std::printf("eval: %s\n", e.eval("(format \"%S\" " + probe + ")").c_str());
    int bad = 0;
    if (!expect_eval.empty()) {
        const auto r = e.eval(expect_eval);
        std::printf("expect-eval: %s\n", r.c_str());
        if (r != "t") { std::printf("  FAIL %s\n", expect_eval.c_str()); ++bad; }
    }
    if (!expect.empty()) {
        bool shown = false;
        for_each_window(m.tree, [&](const Window& x) { shown = shown || x.buffer.name == expect; });
        if (!shown) { std::printf("  FAIL the frame doesn't show %s\n", expect.c_str()); ++bad; }
        const auto errs = e.eval("eemacs--state-errors");
        if (errs != "nil") { std::printf("  FAIL frame-state errors: %s\n", errs.c_str()); ++bad; }
    }
    return bad ? 1 : 0;
}

/// OUT W H live-packages | live-magit: the shared real-package scenes
/// (elisp/scenes.hpp), the same steps and assertions as the GUI's.
struct TuiSceneHost final : eemacs::elisp::scenes::SceneHost {
    live::Model& m;
    int w, h;
    std::filesystem::path dir;
    std::string last;
    TuiSceneHost(live::Model& m_, int w_, int h_, std::filesystem::path d) : m(m_), w(w_), h(h_), dir(std::move(d)) {}
    std::string render_once() {
        live::apply_snapshot(m, eemacs::elisp::engine().snapshot());
        using namespace maya::dsl;
        const auto root = (box()(live::frame(m).build()) | width(w) | height(h)).build();
        return maya::render_to_string(root, w);
    }
    void pump(int frames) override {
        (void)render_once();   // hit rects
        live::sync_frame_size(m, w, h);
        for (int i = 0; i < std::max(1, std::min(frames, 2)); ++i) last = render_once();
    }
    std::vector<eemacs::elisp::scenes::DrawnWindow> windows() override {
        using DW = eemacs::elisp::scenes::DrawnWindow;
        std::vector<DW> out;
        for_each_window(m.tree, [&](const Window& x) {
            DW d{.buffer = x.buffer.name, .selected = x.selected};
            if (const auto r = maya::hit_rect(encode(target::TextArea{x.id}))) d.text_rows = r->h;
            if (x.lisp_mode_line) d.mode_line_text = x.lisp_mode_line->text;
            d.app_buffer = x.app_buffer;
            d.utility = x.utility;
            using C = Display::Caret;
            const auto c = x.caret.value_or(C::block);
            d.caret = c == C::bar ? DW::Caret::bar : c == C::underline ? DW::Caret::underline
                    : c == C::none ? DW::Caret::none : DW::Caret::block;
            out.push_back(std::move(d));
        });
        return out;
    }
    std::vector<eemacs::elisp::scenes::DrawnChild> children() override {
        std::vector<eemacs::elisp::scenes::DrawnChild> out;
        for (const auto& cf : m.child_frames)
            out.push_back({std::to_underlying(cf.anchor), cf.dx, cf.dy, cf.lines.has_value()});
        return out;
    }
    int selected_id() override {
        int id = 0;
        for_each_window(m.tree, [&](const Window& x) { if (x.selected) id = std::to_underlying(x.id); });
        return id;
    }
    void shot(const std::string& name) override { write_file(dir / (name + ".txt"), last); }
};

int live_scene(int argc, char** argv) {
    const std::filesystem::path out = argv[1];
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    const std::string_view which = argv[4];
    std::filesystem::create_directories(out);
    auto started = eemacs::elisp::start({.force_emacs = true, .faces_lisp = eemacs::elisp::faces_setup_lisp(), .welcome = false});
    if (!started) { std::printf("%.*s: skipped, no Emacs Lisp\n", static_cast<int>(which.size()), which.data()); return 0; }
    live::g_project = std::move(started->project);
    live::g_engine = &eemacs::elisp::engine().link();
    auto& e = eemacs::elisp::engine();
    (void)e.eval("(eemacs-set-profile 'emacs 'pc)");
    e.wait_idle();
    live::Model m;
    TuiSceneHost host(m, w, h, std::filesystem::absolute(out));
    host.pump(2);
    const std::string o = std::filesystem::absolute(out).string();
    const int bad = which == "live-magit" ? eemacs::elisp::scenes::scene_magit(e, host, o)
                                          : eemacs::elisp::scenes::scene_packages(e, host, o);
    std::printf("%.*s: %d failure(s)\n", static_cast<int>(which.size()), which.data(), bad);
    return bad ? 1 : 0;
}

} // namespace
#endif

int main(int argc, char** argv) {
#if EEMACS_HAVE_ELISP
    eemacs::elisp::LispScope lisp;
    if (auto rc = eemacs::elisp::run_batch(argc, argv)) return *rc;
    if (argc > 4 && std::string_view(argv[4]) == "startup") return startup(argc, argv);
    if (argc > 4 && (std::string_view(argv[4]) == "live-packages" || std::string_view(argv[4]) == "live-magit"))
        return live_scene(argc, argv);
#endif
    const int w = argc > 1 ? std::atoi(argv[1]) : 120;
    const int h = argc > 2 ? std::atoi(argv[2]) : 36;
    const std::string_view name = argc > 3 ? argv[3] : "base";
    bool ansi = false;
    for (int i = 1; i < argc; ++i) ansi |= std::strcmp(argv[i], "--ansi") == 0;

    constexpr std::string_view kAll[] = {"base", "select", "mx", "buffers", "menu", "context", "treemenu",
                                          "corfu", "whichkey", "magit", "help", "split", "emacs",
                                          "emacs-mx", "quickopen", "welcome-click", "settings", "settings-emacs", "settings-window", "onboarding", "hover", "hover-problem", "problems", "problems-emacs", "filter", "filter-folder", "whichkey-goto", "tabs", "hover-change", "change-menu", "revert", "quit-prompt"};
    for (const auto s : kAll) {
        if (name != "all" && name != s) continue;
        Model m = initial_model();
        scene(m, s);
        if (name == "all") std::printf("\n=== %.*s ===\n", static_cast<int>(s.size()), s.data());
        render(m, w, h, ansi, s);
    }
    return 0;
}
