// eemacs-gui-snap — render every scene headlessly (software rasteriser).
//
//   eemacs-gui-snap [OUT_DIR] [WIDTH] [HEIGHT] [SCENE|all] [--theme NAME]
//
// For each scene: drives the REAL program with real messages (so the
// reducer is exercised too), writes OUT_DIR/<scene>.png, and prints the
// layout audit and a summary of the accessibility tree — a text view of
// what is on screen, for review and CI.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <thread>

#include "editor/start.hpp"

#if EEMACS_HAVE_ELISP
#include <eemacs/elisp/engine.hpp>
#endif

namespace {

using namespace eemacs::app;
using eemacs::gui::encode;
namespace target = eemacs::gui::target;

mayag::KeyEvent key(mayag::Key k, bool ctrl = false, bool alt = false) {
    mayag::KeyEvent e;
    e.key = k;
    e.mods.ctrl = ctrl;
    e.mods.alt = alt;
    return e;
}

template <class A>
void from_top(A& app) {   // show the code pane from line 0 (scenes that aim at fixed lines): wheel up to it
    const auto ta = encode(target::TextArea{eemacs::gui::WindowId{1}});
    app.send(Wheel{mayag::Scrolled{.node = ta, .local = {100, 100}, .delta = {0, 1e6f}}});
    app.tick();
}

template <class A>
void scene(A& app, std::string_view name) {
    if (name == "mx") {
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"win"});
        app.send(KeyMsg{key(mayag::Key::down)});
    } else if (name == "buffers") {
        app.send(KeyMsg{key(mayag::Key::b)});   // read-only notice, then:
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.send(KeyMsg{key(mayag::Key::b)});
    } else if (name == "menu") {
        app.send(Press{mayag::Pressed{.node = encode(target::MenuTitle{eemacs::gui::MenuId{2}})}});
        app.send(KeyMsg{key(mayag::Key::down)});
        app.send(KeyMsg{key(mayag::Key::down)});
    } else if (name == "context") {
        app.send(Press{mayag::Pressed{.node = encode(target::TextArea{eemacs::gui::WindowId{1}}),
                                      .local = {200, 240}, .button = mayag::MouseButton::right}});
    } else if (name == "corfu") {
        app.send(KeyMsg{key(mayag::Key::slash, false, true)});
        app.send(KeyMsg{key(mayag::Key::down)});
    } else if (name == "whichkey") {
        app.send(KeyMsg{key(mayag::Key::x, true)});
    } else if (name == "magit") {
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.send(KeyMsg{key(mayag::Key::g)});
    } else if (name == "eldoc") {
        app.send(Click{mayag::Clicked{.node = encode(target::MenuItem{eemacs::gui::kContextMenu, 6})}});
        app.send(Press{mayag::Pressed{.node = encode(target::TextArea{eemacs::gui::WindowId{1}}),
                                      .local = {200, 240}, .button = mayag::MouseButton::right}});
        app.send(Click{mayag::Clicked{.node = encode(target::MenuItem{eemacs::gui::kContextMenu, 7})}});
    } else if (name == "select") {
        app.send(Press{mayag::Pressed{.node = encode(target::TextArea{eemacs::gui::WindowId{1}}), .local = {60, 300}}});
        app.send(Drag{mayag::Dragged{.node = encode(target::TextArea{eemacs::gui::WindowId{1}}), .local = {380, 390}}});
    } else if (name == "split") {
        app.send(KeyMsg{key(mayag::Key::x, true)});
        app.send(KeyMsg{key(mayag::Key::n3)});
    } else if (name == "light") {
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"theme"});
        app.send(KeyMsg{key(mayag::Key::enter)});   // "Choose Theme…" (or load-theme in Emacs mode)
        app.send(Typed{"operandi"});
        app.send(KeyMsg{key(mayag::Key::enter)});
    } else if (name == "quickopen") {
        mayag::KeyEvent cmd_p;   // ⌘P, as a Mac keyboard sends it
        cmd_p.key = mayag::Key::p;
        cmd_p.mods = mayag::Mods{.super = true, .keymap = mayag::Keymap::mac};
        app.send(KeyMsg{cmd_p});
        app.send(Typed{"tac"});
    } else if (name == "hover" || name == "hover-error") {
        // rest on "first" (a doc card) or on the undeclared "height" (an error card)
        from_top(app);
        if (const auto ta = app.node_rect(encode(target::TextArea{eemacs::gui::WindowId{1}}))) {
            const auto& l = app.model().look;
            const int line = name == "hover" ? 19 : 20, col = name == "hover" ? 14 : 57;
            app.send(Moved{{ta->origin.x + eemacs::gui::TextArea::kTextX + (static_cast<float>(col) + 1.5f) * l.cell_w,
                            ta->origin.y + (static_cast<float>(line) + 0.5f) * l.line_h}});
            app.send(HoverFire{app.model().hover_seq});
        }
    } else if (name == "hover-change") {
        // rest on the gutter's change mark beside line 18 (modified): what it used to be
        from_top(app);
        if (const auto ta = app.node_rect(encode(target::TextArea{eemacs::gui::WindowId{1}}))) {
            const auto& l = app.model().look;
            const auto* w = eemacs::gui::find_window(app.model().tree, eemacs::gui::WindowId{1});
            const float y = w ? w->vp.pos.y_of(17, l.line_h) + 0.5f * l.line_h : 17.5f * l.line_h;
            app.send(Moved{{ta->origin.x - 6, ta->origin.y + y}});
            app.send(HoverFire{app.model().hover_seq});
        }
    } else if (name == "typing") {
        // a new line typed above the problems: they, the change marks and the scroll ticks move down
        auto& mm = const_cast<eemacs::app::Model&>(app.model());
        mm.selected = eemacs::gui::WindowId{1};
        if (auto* w = eemacs::gui::find_window(mm.tree, eemacs::gui::WindowId{1})) w->vp.point = {16, 0};
        app.send(KeyMsg{key(mayag::Key::enter)});
        app.send(KeyMsg{key(mayag::Key::up)});
        app.send(Typed{"    // typed in the preview"});
    } else if (name == "filter") {
        // C-x p / then "tac": the panel narrows to text_area.cpp with its folders
        (void)eemacs::app::run(const_cast<eemacs::app::Model&>(app.model()), eemacs::core::Command::filter_tree);
        for (const auto [k, t] : {std::pair{mayag::Key::t, "t"}, {mayag::Key::a, "a"}, {mayag::Key::c, "c"}}) {
            mayag::KeyEvent e;
            e.key = k;
            app.send(eemacs::app::KeyMsg{e});
            app.send(eemacs::app::Typed{t});
        }
    } else if (name == "treemenu") {
        // right-click text_area.cpp in the project panel (row 10 with the default folders)
        app.send(Press{mayag::Pressed{.node = encode(target::SidebarRow{10}), .local = {80, 12},
                                      .button = mayag::MouseButton::right}});
    } else if (name == "onboarding") {
        app.send(Click{mayag::Clicked{.node = encode(target::MenuTitle{eemacs::gui::MenuId{5}})}});
        app.send(Click{mayag::Clicked{.node = encode(target::MenuItem{eemacs::gui::MenuId{5}, 4})}});
    } else if (name == "settings" || name == "settings-init") {
        // the start page's Settings card opens Settings in that pane; flip a switch
        app.send(Click{mayag::Clicked{.node = encode(target::PageAction{eemacs::gui::WindowId{2}, 4})}});
        app.send(Click{mayag::Clicked{.node = encode(target::PageTab{eemacs::gui::WindowId{2}, 1})}});   // Editor
        app.send(Click{mayag::Clicked{.node = encode(target::PageSetting{
            eemacs::gui::WindowId{2}, static_cast<std::uint8_t>(setting_index(eemacs::core::Setting::fill_column)), 0})}});
    } else if (name == "settings-look" || name == "settings-window") {
        app.send(Click{mayag::Clicked{.node = encode(target::PageAction{eemacs::gui::WindowId{2}, 4})}});
        app.send(Click{mayag::Clicked{.node = encode(target::PageTab{eemacs::gui::WindowId{2},
                                                                    static_cast<std::uint8_t>(name == "settings-look" ? 0 : 2)})}});
    } else if (name == "bigtype") {
        auto& mm = const_cast<eemacs::app::Model&>(app.model());
        using S = eemacs::core::Setting;
        change_setting(mm, S::ui_font_size, 3);
        change_setting(mm, S::code_font_size, 4);
        change_setting(mm, S::line_spacing, 2);
        change_setting(mm, S::panel_width, 2);
    } else if (name == "look") {
        // every look setting moved off its default: bigger type, roomy lines, square, flat, bar caret
        auto& mm = const_cast<eemacs::app::Model&>(app.model());
        using S = eemacs::core::Setting;
        change_setting(mm, S::ui_font_size, 2);
        change_setting(mm, S::code_font_size, 3);
        change_setting(mm, S::line_spacing, 2);
        change_setting(mm, S::corners, 0);
        change_setting(mm, S::shadows, 0);
        change_setting(mm, S::cursor_style, 1);
        change_setting(mm, S::panel_width, 2);
        change_setting(mm, S::fill_width, 0);
        change_setting(mm, S::status_bar, 2);
        change_setting(mm, S::workspace_tabs, 1);
        app.send(KeyMsg{key(mayag::Key::x, true)});   // C-x: which-key, square and flat
    } else if (name == "bare") {
        // the barest window: no menu bar, panel, tabs, breadcrumbs, scroll bar or numbers
        auto& mm = const_cast<eemacs::app::Model&>(app.model());
        using S = eemacs::core::Setting;
        for (auto s : {S::menu_bar, S::project_panel, S::file_tabs, S::breadcrumbs, S::scroll_bar, S::fill_column})
            change_setting(mm, s, 0);
        change_setting(mm, S::line_numbers, 2);
        change_setting(mm, S::workspace_tabs, 2);
    } else if (name == "emacs") {
        // Help › Emacs Mode: Lisp names, C-x notation, init.el and *scratch*
        app.send(Click{mayag::Clicked{.node = encode(target::MenuTitle{eemacs::gui::MenuId{5}})}});
        app.send(Click{mayag::Clicked{.node = encode(target::MenuItem{eemacs::gui::MenuId{5}, 3})}});
        app.send(KeyMsg{key(mayag::Key::x, false, true)});
        app.send(Typed{"win"});
    }
}

void a11y_summary(const mayag::Node& root) {
    const auto tree = mayag::a11y::snapshot(root);
    int counts[32] = {};
    std::function<void(const mayag::a11y::Element&)> walk = [&](const mayag::a11y::Element& n) {
        ++counts[static_cast<int>(n.role) & 31];
        for (const auto& k : n.children) walk(k);
    };
    walk(tree.root);
    std::printf("  a11y:");
    for (int r = 0; r < 32; ++r)
        if (counts[r] > 0 && r != static_cast<int>(mayag::a11y::Role::none))
            std::printf(" %s=%d", std::string(mayag::a11y::role_name(static_cast<mayag::a11y::Role>(r))).c_str(), counts[r]);
    std::printf("\n");
}

} // namespace

int main(int argc, char** argv) {
#if EEMACS_HAVE_ELISP
    // Lisp stops before main returns: static destructors must never run under
    // the Lisp thread (statics it initialized are destroyed before atexit hooks)
    eemacs::elisp::LispScope lisp;
#endif
    // the package installer's child, as eemacs-gui is
    if (const auto rc = eemacs::app::run_batch(argc, argv)) return *rc;
    const std::string out = argc > 1 ? argv[1] : "snap";
    const float w = argc > 2 ? static_cast<float>(std::atof(argv[2])) : 1440.0f;
    const float h = argc > 3 ? static_cast<float>(std::atof(argv[3])) : 900.0f;
    const std::string_view which = argc > 4 ? argv[4] : "all";
    std::filesystem::create_directories(out);
#if EEMACS_HAVE_ELISP
    // startup [--config DIR] [--keys KEYS] [--type TEXT] [--wait MS] [ARGS...]: exactly what
    // `eemacs-gui ARGS` starts (start_backend), on a copy of DIR's config (a
    // user's custom.el / init.el; none: a first launch), then KEYS and TEXT,
    // then MS of idle time for timers
    if (which == "startup") {
        std::string config, keys, text, probe, expect;
        int wait_ms = 0;
        std::string then_keys;   // keys after TEXT (C-c C-c to finish a commit message)
        std::string expect_eval; // a form that must evaluate to t at the end
        std::vector<std::string> args;
        for (int i = 5; i < argc; ++i) {
            const std::string_view a = argv[i];
            if (a == "--config" && i + 1 < argc) config = argv[++i];
            else if (a == "--keys" && i + 1 < argc) keys = argv[++i];
            else if (a == "--type" && i + 1 < argc) text = argv[++i];
            else if (a == "--eval" && i + 1 < argc) probe = argv[++i];
            else if (a == "--wait" && i + 1 < argc) wait_ms = std::atoi(argv[++i]);
            else if (a == "--then" && i + 1 < argc) then_keys = argv[++i];
            else if (a == "--emacs-init" && i + 1 < argc) eemacs::app::g_emacs_init = std::filesystem::absolute(argv[++i]);
            else if (a == "--expect-eval" && i + 1 < argc) expect_eval = argv[++i];
            else if (a == "--expect" && i + 1 < argc) expect = argv[++i];
            else args.emplace_back(a);
        }
        const auto copy = std::filesystem::absolute(std::filesystem::path(out) / "config");
        std::filesystem::remove_all(copy);
        std::filesystem::create_directories(copy);
        if (!config.empty())
            std::filesystem::copy(config, copy, std::filesystem::copy_options::recursive);
        eemacs::app::g_config_path = copy.string();
        eemacs::app::g_first_run = true;
        if (!eemacs::app::start_backend(args)) { std::printf("startup: skipped, no Emacs Lisp\n"); return 0; }
        auto& e = eemacs::elisp::engine();
        mayag::AppConfig cfg;
        cfg.size = {w, h};
        cfg.fonts = eemacs::app::fonts();
        cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
        return mayag::run_headless<eemacs::app::App>(std::move(cfg), [&](auto& app) {
            const auto settle = [&] {
                e.wait_idle();
                for (int i = 0; i < 3; ++i) app.tick();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 30; ++i) app.tick();
            };
            settle();
            const auto shot = [&](const std::string& name) {
                const auto& fb = app.window().framebuffer();
                const std::string path = out + "/" + name + ".png";
                (void)mayag::imageio::write_png(path, fb.to_rgba8(), fb.width(), fb.height());
                const auto issues = mayag::layout::audit(app.tree());
                std::printf("%-9s %s  layout issues: %zu\n", name.c_str(), path.c_str(), issues.size());
                if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 20).c_str());
            };
            shot("startup");
            if (!keys.empty() || !text.empty()) {
                // idle time (which-key, eldoc timers; a command's async work, like
                // magit's commit buffer arriving from git): a person's pause
                const auto pause = [&] {
                    if (wait_ms <= 0) return;
                    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms);
                    while (std::chrono::steady_clock::now() < until) {
                        app.send(eemacs::app::EngineFrame{});
                        app.tick();
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                    settle();
                };
                const auto timed = [&](const char* what, std::uint64_t seq) {
                    const auto t0 = std::chrono::steady_clock::now();
                    const bool ok = e.wait_for(seq);
                    std::printf("  %s: %s in %.0f ms\n", what, ok ? "idle" : "NOT IDLE",
                                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                };
                if (!keys.empty()) timed("keys", e.keys(keys));
                pause();
                if (!text.empty()) timed("type", e.type(text));
                if (!then_keys.empty()) {
                    timed("then", e.keys(then_keys));
                    pause();
                }
                settle();
                shot("startup-keys");
            }
            const auto s = e.snapshot();
            std::printf("model: %s, windows:", app.model().snapshot ? "engine" : "BENCH");
            eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) {
                std::printf(" [%s]", x.buffer.name.c_str());
            });
            std::printf("\n");
            if (s) {
                std::printf("snapshot seq=%llu selected=%d layout=%d windows:", static_cast<unsigned long long>(s->seq), s->selected,
                            static_cast<int>(s->layout.kind));
                for (const auto& v : s->windows) std::printf(" %d->%llu", v.id, static_cast<unsigned long long>(v.buffer));
                std::printf(" buffers:");
                for (const auto& b : s->buffers) std::printf(" [%s]", b.name.c_str());
                std::printf("\n");
                if (!s->echo.empty()) std::printf("echo: %s\n", s->echo.c_str());
            }
            if (!probe.empty()) {
                std::printf("eval: %s\n", e.eval("(format \"%S\" " + probe + ")").c_str());
            }
            // --expect: the frame draws that buffer, and every part of Lisp's
            // frame state was computed (a broken part blanks nothing, but is a bug)
            int bad = 0;
            if (!expect_eval.empty()) {
                const auto r = e.eval(expect_eval);
                std::printf("expect-eval: %s\n", r.c_str());
                if (r != "t") { std::printf("  FAIL %s\n", expect_eval.c_str()); ++bad; }
            }
            if (!expect.empty()) {
                bool shown = false;
                eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) {
                    shown = shown || x.buffer.name == expect;
                });
                if (!shown) { std::printf("  FAIL the frame doesn't show %s\n", expect.c_str()); ++bad; }
                const auto errs = e.eval("eemacs--state-errors");
                if (errs != "nil") { std::printf("  FAIL frame-state errors: %s\n", errs.c_str()); ++bad; }
                // an error in the echo area from startup itself (not the language
                // server's own news, which depends on clangd and the machine)
                if (s && s->echo.find("rror") != std::string::npos && !s->echo.starts_with("[eglot]") &&
                    !s->echo.starts_with("[jsonrpc]")) {
                    std::printf("  FAIL echo: %s\n", s->echo.c_str());
                    ++bad;
                }
                // back from another app: the project and git are re-read on a
                // worker; the frame that handles focus must not wait for them
                // best of three: a loaded machine can slow one frame, but blocking
                // work (the old 25 ms rescan) is slow every time
                double ms = 1e9;
                for (int k = 0; k < 3; ++k) {
                    const auto t0 = std::chrono::steady_clock::now();
                    app.send(eemacs::app::Focused{true});
                    ms = std::min(ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                    for (int i = 0; i < 10; ++i) app.tick();
                }
                std::printf("  focus: %.2f ms on the UI thread\n", ms);
                if (ms > 8.0) { std::printf("  FAIL focus blocked the frame (%.2f ms)\n", ms); ++bad; }
                if (!eemacs::app::g_project || eemacs::app::g_project->tree().empty()) { std::printf("  FAIL project lost after rescan\n"); ++bad; }
            }
            return bad;
        });
    }
    // live*: the real engine (elispp) behind the frame: a file opened with
    // C-x C-f, edited, the window split — all by Lisp, drawn by mayag
    if (which == "live" || which == "live-mx" || which == "live-find" || which == "live-welcome" || which == "live-toggle" ||
        which == "live-git" || which == "live-search" || which == "live-code" || which == "live-mc" || which == "live-theme" || which == "live-faces" || which == "live-childframe" || which == "live-hover" || which == "live-menu" || which == "live-custom" || which == "live-yield" || which == "live-margins" || which == "live-images" || which == "live-magit" || which == "live-install" || which == "live-packages") {
        auto& e = eemacs::elisp::engine();
        if (!e.ok()) { std::printf("live: skipped, no Emacs Lisp for elispp\n"); return 0; }
        (void)e.eval(eemacs::app::faces_setup_lisp());
        // live-git / live-search: a small committed repo, then edits on top of it
        std::filesystem::path project_root = eemacs::core::Project::root_of(std::filesystem::current_path());
        if (which == "live-git" || which == "live-search" || which == "live-code" || which == "live-mc") {
            const auto repo = std::filesystem::absolute(std::filesystem::path(out) / "repo");
            std::filesystem::remove_all(repo);
            std::filesystem::create_directories(repo / "src");
            std::ofstream(repo / "src" / "main.c") << "#include <stdio.h>\n\nint main(void) {\n    int count = 0;\n"
                                                     "    printf(\"hello\\n\");\n    return count;\n}\n";
            std::ofstream(repo / "README.md") << "# repo\n\nCount things.\n";
            const auto sh = "cd '" + repo.string() + "' && git init -q && git -c user.email=t@t -c user.name=t add . && "
                            "git -c user.email=t@t -c user.name=t commit -qm init >/dev/null 2>&1";
            if (std::system(sh.c_str()) != 0) { std::printf("live: skipped, no git\n"); return 0; }
            std::ofstream(repo / "notes.txt") << "new file\n";
            project_root = repo;
            (void)e.eval("(setq default-directory \"" + repo.string() + "/\")");
            (void)e.eval("(progn (delete-other-windows) (find-file \"" + (repo / "src" / "main.c").string() + "\"))");
            if (which == "live-git")   // a changed line, two added, one removed: unsaved
                (void)e.eval("(progn (goto-char (point-min)) (forward-line 3) (end-of-line) (insert \" // counted\")"
                             " (forward-line 1) (insert \"    count++;\\n    count++;\\n\")"
                             " (forward-line 1) (delete-region (line-beginning-position) (1+ (line-end-position))))");
            if (which == "live-search") { (void)e.keys("M-s p"); (void)e.type("count"); }
            if (which == "live-mc") {   // a beginner's Ctrl+D, three times, on 'count'
                (void)e.eval("(progn (eemacs-set-profile 'beginner 'pc) (setq eemacs-auto-complete nil)"
                             " (goto-char (point-min)) (search-forward \"count\") (backward-char 2))");
                for (int i = 0; i < 3; ++i) (void)e.send(eemacs::core::Key{.ch = U'd', .ctrl = true});
                e.wait_idle();
            }
            if (which == "live-code") {   // clangd: a problem underlined, then the completion popup
                (void)e.eval("(progn (goto-char (point-min)) (insert \"struct point { int xcoord; int ycoord; };\\n\")"
                             " (search-forward \"return count;\") (end-of-line) (insert \"\\n    struct point p;\\n    int y = missing_name;\\n    p.\"))");
                for (int i = 0; i < 50; ++i) {
                    (void)e.eval("(sit-for 0.1)");
                    e.wait_idle();
                    const auto s = e.snapshot();
                    const auto* w = s->selected_window();
                    const auto* b = w ? s->buffer(w->buffer) : nullptr;
                    if (b && !b->diagnostics.empty()) break;
                }
                e.wait_for(e.keys("C-e M-/"), 10);   // edits come from commands in use: eglot syncs on them
                if (!e.snapshot()->popup) { std::printf("  FAIL no completion popup\n"); }
            }
            e.wait_idle();
        } else {
        const auto file = std::filesystem::path(out) / "live.c";
        std::ofstream(file) << "// eemacs: elispp is the backend of everything\n#include <stdio.h>\n\n"
                               "int main(void) {\n    printf(\"hello\\n\");\n    return 0;\n}\n";
        (void)e.keys("C-x C-f C-a C-k");
        (void)e.type(std::filesystem::absolute(file).string());
        (void)e.keys("RET C-n C-n C-n C-n C-e");
        (void)e.type("  /* typed through Lisp */");
        e.wait_for(e.keys("C-x 3 C-x o C-x b *scratch* RET C-x o"));
        }
        if (which == "live-mx") { (void)e.keys("M-x"); e.wait_for(e.type("buf")); }
        if (which == "live-welcome") {
            (void)e.eval("(eemacs-start \"" + std::filesystem::absolute(out).string() + "\" nil)");
            (void)e.eval("(progn (delete-other-windows) (eemacs-show-page \"Welcome\"))");
            e.wait_idle();
        }
        if (which == "live-find") {
            (void)e.keys("C-x C-f C-a C-k");
            e.wait_for(e.type(std::filesystem::absolute(std::filesystem::path("/usr/share/emacs/31.1/lisp")).string() + "/"));
        }
        eemacs::app::g_engine = &e.link();
        eemacs::app::g_project = std::make_shared<const eemacs::core::Project>(eemacs::core::Project::scan(project_root));
        if (argc > 5 && std::string_view(argv[5]) == "--beginner") eemacs::app::g_start_beginner = true;
        else eemacs::app::g_start_emacs = true;
        mayag::AppConfig cfg;
        cfg.size = {w, h};
        cfg.fonts = eemacs::app::fonts();
        cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
        return mayag::run_headless<eemacs::app::App>(std::move(cfg), [&](auto& app) {
            for (int i = 0; i < 3; ++i) app.tick();
            app.send(eemacs::app::EngineFrame{});
            int bad = 0;
            if (which == "live-git") {
                // the change bars: line 3 changed, 4-5 added, a removal mark where
                // 'return count;' was (now '}'); the panel: src modified, notes.txt untracked
                const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
                std::string bars;
                if (w) for (const auto& f : w->vp.fringe)
                    bars += std::to_string(f.line) + (f.mark == eemacs::gui::FringeMark::added ? "+" :
                                                      f.mark == eemacs::gui::FringeMark::modified ? "~" : "-");
                std::printf("  bars: %s\n", bars.c_str());
                if (bars != "3~4+5+7-") ++bad;
                const auto sb = eemacs::app::sidebar_of(app.model());
                std::string marks;
                for (const auto& r : sb.rows) if (r.git) marks += r.name + "=" + std::string(1, r.git) + " ";
                std::printf("  panel: %s\n", marks.c_str());
                if (marks.find("notes.txt=?") == std::string::npos) ++bad;
                // saved: still modified against HEAD (git status agrees after the save)
                (void)e.eval("(save-buffer)");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                const auto sb2 = eemacs::app::sidebar_of(app.model());
                bool src_m = false;
                for (const auto& r : sb2.rows) src_m |= r.name == "src" && r.git == 'M';
                std::printf("  after save: src %s\n", src_m ? "M" : "clean");
                if (!src_m) ++bad;
            }
            if (which == "live-theme") {
                // Faces are Lisp's: a theme init.el loads, set-face-attribute, and
                // the picker all restyle the frame through Lisp's face table.
                auto& mm = const_cast<eemacs::app::Model&>(app.model());
                const auto settle = [&] {
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 60; ++i) app.tick();
                };
                // the text area's background, sampled mid-window
                const auto window_px = [&] {
                    const auto& fb = app.window().framebuffer();
                    const auto px = fb.to_rgba8();
                    const std::size_t x = static_cast<std::size_t>(fb.width()) * 3 / 4, y = static_cast<std::size_t>(fb.height()) * 3 / 4;
                    const std::size_t i = (y * static_cast<std::size_t>(fb.width()) + x) * 4;
                    return static_cast<std::uint32_t>(px[i]) << 16 | static_cast<std::uint32_t>(px[i + 1]) << 8 | px[i + 2];
                };
                const auto step = [&](const char* what, std::uint32_t want_bg, std::string_view want_theme) {
                    settle();
                    const auto got = window_px();
                    const auto& th = eemacs::app::current_theme(app.model());
                    const bool ok = got == want_bg && th.name == want_theme;
                    std::printf("  %s %-34s theme=%-16s window #%06x (want #%06x)\n", ok ? "ok  " : "FAIL", what,
                                std::string(th.name).c_str(), got, want_bg);
                    if (!ok) ++bad;
                    const auto& fb = app.window().framebuffer();
                    std::string slug(what);
                    for (auto& c : slug) if (!std::isalnum(static_cast<unsigned char>(c))) c = '-';
                    (void)mayag::imageio::write_png(out + "/theme-" + slug + ".png", fb.to_rgba8(), fb.width(), fb.height());
                };
                (void)e.eval("(progn (delete-other-windows) (find-file \"" + std::filesystem::absolute(std::filesystem::path(out) / "hello.c").string() + "\"))");
                (void)e.eval("(eemacs-load-theme 'modus-operandi)");   // Emacs's own theme file
                step("load-theme modus-operandi", 0xffffff, "modus-operandi");
                (void)e.eval("(set-face-attribute 'default nil :background \"#20242c\" :foreground \"#e0e0e0\")");
                step("set-face-attribute default", 0x20242c, "modus-operandi");
                // a house theme from the picker: Lisp loads its deftheme
                for (std::size_t i = 0; i < eemacs::gui::themes::all().size(); ++i)
                    if (eemacs::gui::themes::all()[i]->name == "nord") eemacs::app::apply_theme(mm, i);
                const auto nord_bg = [] {
                    const auto c = eemacs::gui::themes::nord.bg_window;
                    auto ch = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
                    return ch(c.c0) << 16 | ch(c.c1) << 8 | ch(c.c2);
                }();
                step("picker: nord (a deftheme)", nord_bg, "nord");
                const auto lisp_sees = e.eval("(list (car custom-enabled-themes) (face-attribute 'default :background))");
                std::printf("  Lisp sees %s\n", lisp_sees.c_str());
                if (lisp_sees.find("nord") == std::string::npos) ++bad;
                (void)e.eval("(eemacs-load-theme 'modus-vivendi)");
                step("load-theme modus-vivendi", 0x000000, "modus-vivendi");
            }
            if (which == "live-faces") {
                // Packages' own faces: dired's listing, and a propertized buffer
                (void)e.eval("(progn (delete-other-windows) (dired \"" + std::filesystem::absolute(project_root).string() +
                             "\") (split-window-right) (other-window 1)"
                             " (switch-to-buffer (get-buffer-create \"*faces*\")) (erase-buffer)"
                             " (insert (propertize \"Heading in bold red\" 'face '(:foreground \"#ff5f5f\" :weight bold :height 1.2)) \"\\n\\n\""
                             " (propertize \"a link\" 'face 'link) \"  \" (propertize \"an error\" 'face 'error) \"  \""
                             " (propertize \"success\" 'face 'success) \"\\n\" (propertize \" highlighted \" 'face '(:background \"#3a3a6a\"))"
                             " \"  \" (propertize \"italic shadow\" 'face '(shadow italic)) \"  \" (propertize \"struck\" 'face '(:strike-through t))) (goto-char 1) (other-window 1))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 60; ++i) app.tick();
                const auto snap = e.snapshot();
                std::size_t styled = 0;
                for (const auto& b : snap->buffers)
                    for (int li = 0; li < std::min(40, b.doc.line_count()); ++li)
                        for (const auto& sp : b.doc.syntax(li)) styled += sp.face != 0;
                std::printf("  runs drawn with a package face: %zu (dired + *faces*)\n", styled);
                if (styled < 10) ++bad;
                // org folding and overlay strings, in the left window
                const auto org = std::filesystem::absolute(std::filesystem::path(out) / "notes.org");
                std::ofstream(org) << "* Project\n** Done item\nhidden body line 1\nhidden body line 2\n** Open item\nvisible text\n* Ideas\nmore\n";
                (void)e.eval("(progn (find-file \"" + org.string() + "\") (org-mode) (goto-char 1) (search-forward \"Done item\")"
                             " (org-cycle) (goto-char (point-max)) (insert \"call(1, 2);\")"
                             " (let ((o (make-overlay (- (point) 5) (- (point) 5)))) (overlay-put o 'before-string (propertize \"y: \" 'face 'shadow)))"
                             " (let ((o (make-overlay (point) (point)))) (overlay-put o 'after-string (propertize \"  // inlay after\" 'face 'font-lock-comment-face)))"
                             " (goto-char 1))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 60; ++i) app.tick();
                const auto* sw = e.snapshot()->selected_window();
                const int folded = sw && sw->display ? sw->display->hidden_in(0, 100) : 0;
                std::printf("  org: %d lines folded by org-cycle\n", folded);
                if (folded != 2) ++bad;
                const auto& fb = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/org.png", fb.to_rgba8(), fb.width(), fb.height());
                // a customized mode line (as init.el or doom-modeline sets it) and a
                // mode's header line: Lisp's own lines replace the native bars
                (void)e.eval("(progn (setq-default mode-line-format '(\" \" (:propertize \"%b\" face (:foreground \"#f5a97f\" :weight bold))"
                             " \"  L%l  \" (:propertize mode-name face font-lock-keyword-face) \"  \" (:eval (format \"%d chars\" (buffer-size)))))"
                             " (dolist (b (buffer-list)) (with-current-buffer b (kill-local-variable 'mode-line-format)))"
                             " (with-current-buffer \"*faces*\" (setq header-line-format (propertize \" Header from Lisp\" 'face 'bold))))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 60; ++i) app.tick();
                const auto snap2 = e.snapshot();
                int lisp_lines = 0;
                for (const auto& wv : snap2->windows) lisp_lines += (wv.mode_line && !wv.mode_line->none) + (wv.header_line && !wv.header_line->none);
                const auto* sel = snap2->selected_window();
                std::printf("  Lisp-formatted lines: %d; selected mode line: \"%s\" (%zu face runs)\n", lisp_lines,
                            sel && sel->mode_line ? sel->mode_line->text.c_str() : "", sel && sel->mode_line ? sel->mode_line->runs.size() : 0);
                if (lisp_lines != 3 || !sel || !sel->mode_line || sel->mode_line->text.find("notes.org") == std::string::npos ||
                    sel->mode_line->runs.size() < 2)
                    ++bad;
                const auto& fb2 = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/mode-line.png", fb2.to_rgba8(), fb2.width(), fb2.height());
                // GNU's tab-line-mode with a format of its own (a package's, a
                // user's): Lisp's tab line replaces the native one, and clicking a
                // tab runs tab-line's own [tab-line mouse-1] binding. (The stock
                // format is drawn by the native file tabs instead.)
                std::printf("  tab-line on: %s\n", e.eval("(progn (global-tab-line-mode 1) (dolist (b (buffer-list)) (with-current-buffer b"
                             " (setq tab-line-format '(\"\" (:eval (tab-line-format)))))) tab-line-format)").c_str());
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 60; ++i) app.tick();
                const auto* tsel = e.snapshot()->selected_window();
                const bool has_tl = tsel && tsel->tab_line && !tsel->tab_line->none;
                std::printf("  tab line: \"%s\" (%zu clickable)\n", has_tl ? tsel->tab_line->text.c_str() : "",
                            has_tl ? tsel->tab_line->clicks.size() : 0);
                if (!has_tl || tsel->tab_line->text.find("notes.org") == std::string::npos) {
                    ++bad;
                    std::printf("  FAIL tab line; Lisp says %s\n",
                                e.eval("(list eemacs--state-errors tab-line-format (nth 2 (eemacs--format-lines (selected-window))))").c_str());
                }
                // click the first tab that isn't the current buffer, through the GUI's dispatch
                std::string before = e.eval("(buffer-name (window-buffer (selected-window)))");
                bool clicked = false;
                if (has_tl)
                    for (const auto& k : tsel->tab_line->clicks) {
                        const auto label = tsel->tab_line->text.substr(k.beg, k.end - k.beg);
                        if (label.find("notes.org") != std::string::npos || label.size() < 3) continue;
                        (void)eemacs::app::engine_click(const_cast<eemacs::app::Model&>(app.model()), eemacs::gui::encode(eemacs::gui::target::FormatLinePart{
                                                                eemacs::gui::WindowId{static_cast<std::uint16_t>(tsel->id)},
                                                                2, static_cast<std::uint16_t>(k.charpos)}),
                                                        {}, 1, mayag::MouseButton::left);
                        clicked = true;
                        break;
                    }
                e.wait_idle();
                const std::string after = e.eval("(buffer-name (window-buffer (selected-window)))");
                std::printf("  clicked a tab: %s -> %s\n", before.c_str(), after.c_str());
                if (!clicked || after == before) ++bad;
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 60; ++i) app.tick();
                const auto& fb3 = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/tab-line.png", fb3.to_rgba8(), fb3.width(), fb3.height());
                (void)e.eval("(global-tab-line-mode -1)");
            }
            if (which == "live-childframe") {
                // A posframe-style child frame, made the way posframe/corfu make
                // them: its own buffer, a parent-frame, positioned in cells.
                (void)e.eval("(progn (delete-other-windows) (find-file \"" + std::filesystem::absolute(std::filesystem::path(out) / "hello.c").string() + "\")"
                             " (let* ((buf (get-buffer-create \" *posframe-test*\"))"
                             "        (f (make-frame `((parent-frame . ,(selected-frame)) (minibuffer . nil) (width . 28) (height . 4)"
                             "                         (left . 14) (top . 6) (visibility . nil) (no-accept-focus . t) (child-frame-border-width . 1)))))"
                             "   (with-current-buffer buf (erase-buffer)"
                             "     (insert (propertize \"printf\" 'face 'font-lock-function-name-face) \"  function\\n\""
                             "             (propertize \"puts\" 'face 'font-lock-function-name-face) \"    function\\n\""
                             "             (propertize \"putchar\" 'face '(:weight bold)) \" function\\n\""
                             "             (propertize \"pthread_t\" 'face 'font-lock-type-face) \" type\") (goto-char 1))"
                             "   (set-window-buffer (frame-root-window f) buf)"
                             "   (set-frame-position f 18 5)"
                             "   (make-frame-visible f)"
                             "   (setq eemacs--test-child f)))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 60; ++i) app.tick();
                const auto snap = e.snapshot();
                std::printf("  child frames: %zu", snap->child_frames.size());
                if (!snap->child_frames.empty()) {
                    const auto& cf = snap->child_frames[0];
                    const auto* cw = snap->window(cf.window);
                    const auto* cb = cw ? snap->buffer(cw->buffer) : nullptr;
                    std::printf(" at %d,%d %dx%d showing \"%s\"", cf.left, cf.top, cf.width, cf.height, cb ? cb->name.c_str() : "?");
                    if (cf.left != 18 || cf.top != 5 || cf.width != 28 || !cb || cb->name != " *posframe-test*") ++bad;
                }
                std::printf("\n");
                if (snap->child_frames.size() != 1) ++bad;
                // the frame's own windows don't include it
                std::size_t laid_out = 0;
                eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window&) { ++laid_out; });
                if (laid_out != 1) ++bad;
                const auto& fb = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/childframe.png", fb.to_rgba8(), fb.width(), fb.height());
                // a click inside it, through the GUI's dispatch: the binding at that
                // character runs, and the selected window stays the parent's
                (void)e.eval("(progn (defvar eemacs--test-picked nil) (with-current-buffer \" *posframe-test*\""
                             " (put-text-property 1 7 'keymap (let ((m (make-sparse-keymap))) (define-key m [mouse-1]"
                             "   (lambda (ev) (interactive \"e\") (setq eemacs--test-picked (with-current-buffer (window-buffer (posn-window (event-start ev))) (buffer-substring-no-properties 1 7))))) m)))"
                             " (modify-frame-parameters eemacs--test-child '((no-accept-focus . t))))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                {
                    auto& mm = const_cast<eemacs::app::Model&>(app.model());
                    const auto cid = e.snapshot()->child_frames.empty() ? 0 : e.snapshot()->child_frames[0].window;
                    const auto node = eemacs::gui::encode(eemacs::gui::target::TextArea{eemacs::gui::WindowId{static_cast<std::uint16_t>(cid)}});
                    const mayag::Vec2 at{eemacs::gui::TextArea::kTextX + 2.5f * mm.look.cell_w, mm.look.line_h * 0.5f};
                    const std::string before = e.eval("(buffer-name (window-buffer (selected-window)))");
                    (void)eemacs::app::engine_press(mm, node, at, mayag::MouseButton::left, {});
                    (void)eemacs::app::engine_click(mm, node, at, 1, mayag::MouseButton::left);
                    e.wait_idle();
                    const std::string picked = e.eval("eemacs--test-picked");
                    const std::string after = e.eval("(buffer-name (window-buffer (selected-window)))");
                    std::printf("  click in the child frame: picked %s, selected stays %s -> %s\n", picked.c_str(), before.c_str(), after.c_str());
                    if (picked != "\"printf\"" || after != before) ++bad;
                }
                // hidden, then deleted: gone from the picture
                (void)e.eval("(make-frame-invisible eemacs--test-child)");
                e.wait_idle();
                if (!e.snapshot()->child_frames.empty()) ++bad;
                (void)e.eval("(delete-frame eemacs--test-child)");
                e.wait_idle();
                std::printf("  after hide+delete: %zu child frames, %s frames\n", e.snapshot()->child_frames.size(),
                            e.eval("(length (frame-list))").c_str());
                if (e.eval("(length (frame-list))") != "1") ++bad;
            }
            if (which == "live-hover") {
                // dired: file names carry mouse-face and help-echo; hovering one
                // highlights it (no Lisp per move) and shows its help card
                (void)e.eval("(progn (delete-other-windows) (dired \"" + std::filesystem::absolute(project_root).string() + "\")"
                             " (goto-char (point-min)) (search-forward \"CMakeLists.txt\") (goto-char (match-beginning 0)))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 30; ++i) app.tick();
                const auto& mm = app.model();
                const auto* w = eemacs::gui::find_window(mm.tree, mm.selected);
                std::printf("  hover regions: %zu\n", w ? w->vp.hover.size() : 0);
                if (!w || w->vp.hover.size() < 5) ++bad;
                // the pointer over CMakeLists.txt (point's line and column)
                const auto it = w ? mm.text_rects.find(std::to_underlying(w->id)) : mm.text_rects.end();
                if (w && it != mm.text_rects.end()) {
                    const mayag::Rect r{it->second.position.target(), it->second.extent.target()};
                    const int row = w->vp.point.line - w->vp.pos.top;
                    const mayag::Vec2 at{r.origin.x + eemacs::gui::TextArea::kTextX + (static_cast<float>(w->vp.point.col) + 2.5f) * mm.look.cell_w,
                                         r.origin.y + (static_cast<float>(row) + 0.5f) * mm.look.line_h};
                    app.send(eemacs::app::Moved{at});
                    for (int i = 0; i < 90; ++i) app.tick();
                    const auto* w2 = eemacs::gui::find_window(app.model().tree, app.model().selected);
                    const auto* hr = w2 && w2->vp.hovered >= 0 ? &w2->vp.hover[static_cast<std::size_t>(w2->vp.hovered)] : nullptr;
                    const bool card = app.model().hover.has_value() || app.model().hover_pending.has_value();
                    std::printf("  hovering CMakeLists.txt: region %s, help \"%s\", card %s\n", hr ? "lit" : "none",
                                hr ? hr->help.c_str() : "", card ? "yes" : "no");
                    if (!hr || !hr->highlight || hr->help.empty() || !card) ++bad;
                    const auto& fb = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/hover.png", fb.to_rgba8(), fb.width(), fb.height());
                    app.send(eemacs::app::Moved{{r.origin.x + 4, r.origin.y + r.size.y - 4}});   // off the text
                    const auto* w3 = eemacs::gui::find_window(app.model().tree, app.model().selected);
                    std::printf("  moved off: %s\n", w3 && w3->vp.hovered < 0 ? "cleared" : "still lit");
                    if (!w3 || w3->vp.hovered >= 0) ++bad;
                } else {
                    ++bad;
                }
            }
            if (which == "live-menu") {
                // context-menu-mode: a right-click builds Emacs's own menu
                // (context-menu-functions), drawn natively; items run in Lisp
                (void)e.eval("(progn (delete-other-windows) (find-file \"" + std::filesystem::absolute(std::filesystem::path(out) / "hello.c").string() + "\")"
                             " (erase-buffer) (insert \"int main(void) {\\n  return 0;\\n}\\n\") (goto-char 1) (context-menu-mode 1))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 20; ++i) app.tick();
                auto& mm = const_cast<eemacs::app::Model&>(app.model());
                const auto node = eemacs::gui::encode(eemacs::gui::target::TextArea{mm.selected});
                (void)eemacs::app::engine_press(mm, node, {eemacs::gui::TextArea::kTextX + 3 * mm.look.cell_w, mm.look.line_h * 1.5f},
                                                mayag::MouseButton::right, {});
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 40; ++i) app.tick();
                const auto menu_labels = [&] {
                    std::string s;
                    if (auto snap = e.snapshot(); snap->lisp_menu)
                        for (const auto& it : *snap->lisp_menu) s += (s.empty() ? "" : " | ") + (it.label.empty() ? std::string("--") : it.label);
                    return s;
                };
                const std::string top = menu_labels();
                std::printf("  context menu: %s\n", top.c_str());
                if (top.find("Select") == std::string::npos) ++bad;
                const auto& fb = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/context-menu.png", fb.to_rgba8(), fb.width(), fb.height());
                const auto click_item = [&](std::string_view label) {
                    const auto snap = e.snapshot();
                    if (!snap->lisp_menu) return false;
                    for (std::size_t i = 0; i < snap->lisp_menu->size(); ++i)
                        if ((*snap->lisp_menu)[i].label == label) {
                            app.send(eemacs::app::Click{mayag::Clicked{.node = eemacs::gui::encode(eemacs::gui::target::MenuItem{
                                                                         eemacs::gui::kLispMenu, static_cast<std::uint8_t>(i)})}});
                            e.wait_idle();
                            app.send(eemacs::app::EngineFrame{});
                            for (int k = 0; k < 20; ++k) app.tick();
                            return true;
                        }
                    return false;
                };
                const bool sub = click_item("Select");
                std::printf("  Select submenu: %s\n", menu_labels().c_str());
                const bool all = click_item("All");
                const std::string region = e.eval("(list (region-active-p) (region-beginning) (region-end) (point-max))");
                std::printf("  after Select > All: %s, menu %s\n", region.c_str(), e.snapshot()->lisp_menu ? "open" : "closed");
                if (!sub || !all || region.find("(t 1 ") != 0 || e.snapshot()->lisp_menu) ++bad;
                // Escape closes an open menu
                (void)eemacs::app::engine_press(mm, node, {eemacs::gui::TextArea::kTextX + 3 * mm.look.cell_w, mm.look.line_h * 0.5f},
                                                mayag::MouseButton::right, {});
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                app.send(eemacs::app::KeyMsg{mayag::KeyEvent{.key = mayag::Key::escape}});
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                std::printf("  Escape: menu %s\n", e.snapshot()->lisp_menu ? "open" : "closed");
                if (e.snapshot()->lisp_menu) ++bad;
                // easy-menu-define, as init.el would: a "Mine" title joins the menu bar
                // (after the stock ones, beside the major mode's "C")
                (void)e.eval("(progn (require 'easymenu) (defvar my-x nil)"
                             " (easy-menu-define my-menu global-map \"Mine\" '(\"Mine\" [\"Say hi\" (message \"hi\") t]"
                             "   [\"Toggle X\" (setq my-x (not my-x)) :style toggle :selected my-x])))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 20; ++i) app.tick();
                std::string extras;
                for (const auto& [k, t] : e.snapshot()->menu_bar_extras) extras += t + " ";
                std::printf("  menu bar extras: %s\n", extras.c_str());
                const auto& ex = e.snapshot()->menu_bar_extras;
                std::size_t mine = ex.size();
                for (std::size_t i = 0; i < ex.size(); ++i) if (ex[i].second == "Mine") mine = i;
                if (mine == ex.size() || extras.find("C ") == std::string::npos) ++bad;
                else {
                    app.send(eemacs::app::Press{mayag::Pressed{.node = eemacs::gui::encode(eemacs::gui::target::MenuTitle{
                                                                   eemacs::gui::MenuId{static_cast<std::uint8_t>(eemacs::gui::kLispMenuBarFirst + mine)}}),
                                                               .button = mayag::MouseButton::left}});
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 30; ++i) app.tick();
                    std::printf("  Mine menu: %s\n", menu_labels().c_str());
                    const auto& fb2 = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/menu-bar.png", fb2.to_rgba8(), fb2.width(), fb2.height());
                    const bool chose = click_item("Toggle X");
                    const std::string x = e.eval("my-x");
                    std::printf("  chose Toggle X: my-x = %s, menu %s\n", x.c_str(), e.snapshot()->lisp_menu ? "open" : "closed");
                    if (!chose || x != "t" || e.snapshot()->lisp_menu) ++bad;
                }
            }
            if (which == "live-custom") {
                // Settings › Packages: a Customize group's options, set through the page
                const auto cfg = std::filesystem::absolute(std::filesystem::path(out) / "config");
                std::filesystem::remove_all(cfg);
                std::filesystem::create_directories(cfg);
                eemacs::app::g_config_path = cfg.string();
                (void)e.eval("(progn (require 'flymake) (delete-other-windows) (find-file \"" +
                             std::filesystem::absolute(std::filesystem::path(out) / "hello.c").string() + "\")"
                             " (setq flymake-wrap-around t) (eemacs-show-page \"Settings\"))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                auto& mm = const_cast<eemacs::app::Model&>(app.model());
                const auto win = mm.selected;
                const int packages = eemacs::app::settings_tab_count(mm) - 1;
                app.send(eemacs::app::Click{mayag::Clicked{.node = eemacs::gui::encode(eemacs::gui::target::PageTab{win, static_cast<std::uint8_t>(packages)})}});
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                const auto* cp = e.snapshot()->custom.get();
                std::printf("  Packages tab: %zu groups, showing %s (%zu options)\n", cp ? cp->groups.size() : 0,
                            cp ? cp->group.c_str() : "-", cp ? cp->items.size() : 0);
                if (!cp || cp->groups.empty()) ++bad;
                // pick flymake in the group chooser
                std::size_t fg = cp ? cp->groups.size() : 0;
                for (std::size_t i = 0; cp && i < cp->groups.size(); ++i) if (cp->groups[i].first == "flymake") fg = i;
                if (cp && fg < cp->groups.size() && fg < 8) {
                    app.send(eemacs::app::Click{mayag::Clicked{.node = eemacs::gui::encode(eemacs::gui::target::PageSetting{
                                                                   win, static_cast<std::uint8_t>(eemacs::app::kCustomFirst - 1), static_cast<std::uint8_t>(fg)})}});
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 30; ++i) app.tick();
                    cp = e.snapshot()->custom.get();
                    std::size_t wrap = cp ? cp->items.size() : 0;
                    for (std::size_t i = 0; cp && i < cp->items.size(); ++i) if (cp->items[i].symbol == "flymake-wrap-around") wrap = i;
                    std::printf("  flymake group: %zu options; Wrap Around is %s\n", cp ? cp->items.size() : 0,
                                cp && wrap < cp->items.size() ? (cp->items[wrap].value ? "on" : "off") : "missing");
                    const auto& fb = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/custom.png", fb.to_rgba8(), fb.width(), fb.height());
                    if (!cp || cp->group != "flymake" || wrap == cp->items.size()) ++bad;
                    else {
                        app.send(eemacs::app::Click{mayag::Clicked{.node = eemacs::gui::encode(eemacs::gui::target::PageSetting{
                                                                       win, static_cast<std::uint8_t>(eemacs::app::kCustomFirst + wrap), 0})}});
                        // the save follows Lisp's new value in a later snapshot: wait for it
                        std::string saved;
                        for (int i = 0; i < 100 && saved.find("'(flymake-wrap-around nil)") == std::string::npos; ++i) {
                            e.wait_idle();
                            app.send(eemacs::app::EngineFrame{});
                            app.tick();
                            std::ifstream in(cfg / "custom.el");
                            saved.assign(std::istreambuf_iterator<char>(in), {});
                            if (saved.find("'(flymake-wrap-around nil)") == std::string::npos)
                                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                        }
                        const std::string v = e.eval("flymake-wrap-around");
                        std::printf("  toggled: Lisp has %s; custom.el %s\n", v.c_str(),
                                    saved.find("'(flymake-wrap-around nil)") != std::string::npos ? "has '(flymake-wrap-around nil)" : "lacks it");
                        if (v != "nil" || saved.find("'(flymake-wrap-around nil)") == std::string::npos) ++bad;
                    }
                } else {
                    ++bad;
                }
                eemacs::app::g_config_path.clear();
            }
            if (which == "live-yield") {
                // the user's completion UI wins: with fido-vertical-mode (Emacs's own
                // vertico-style UI) M-x draws fido's lines, not the native list
                auto& mm = const_cast<eemacs::app::Model&>(app.model());
                (void)e.eval("(progn (delete-other-windows) (fido-vertical-mode 1))");
                (void)e.keys("M-x");
                e.wait_for(e.type("buffer-l"));
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 30; ++i) app.tick();
                const auto snap = e.snapshot();
                const auto* mb = snap->minibuffer ? &*snap->minibuffer : nullptr;
                std::printf("  fido: %zu lines, native list %s, palette %s\n", mb ? mb->lines.size() : 0,
                            mb && mb->completing ? "on" : "off", eemacs::app::engine_palette(mm) ? "shown" : "hidden");
                for (std::size_t i = 0; mb && i < mb->lines.size() && i < 4; ++i) std::printf("    | %s\n", mb->lines[i].text.c_str());
                if (!mb || mb->lines.size() < 2 || mb->completing || eemacs::app::engine_palette(mm) ||
                    mb->lines[0].text.find("M-x buffer-l") == std::string::npos)
                    ++bad;
                const auto& fb = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/fido.png", fb.to_rgba8(), fb.width(), fb.height());
                (void)e.keys("C-g C-g");
                e.wait_idle();
                // fido off (as in GNU, fido-vertical-mode -1 leaves fido-mode on): the native list is back
                (void)e.eval("(progn (fido-mode -1) (icomplete-mode -1))");
                (void)e.keys("M-x");
                e.wait_for(e.type("buffer-l"));
                e.wait_idle();
                const auto snap2 = e.snapshot();
                const bool native = snap2->minibuffer && snap2->minibuffer->completing && snap2->minibuffer->lines.empty();
                std::printf("  fido off: native list %s\n", native ? "back" : "missing");
                if (!native) ++bad;
                (void)e.keys("C-g C-g");
                e.wait_idle();
            }
            if (which == "live-images") {
                // Lisp's images, drawn by mayag: an svg.el drawing (insert-image),
                // Emacs's own splash.svg (create-image :max-width), a PNG with
                // put-image; image-size answers in pixels and columns
                const auto r = e.eval(
                    "(progn (require 'svg) (delete-other-windows) (switch-to-buffer (get-buffer-create \"*images*\")) (erase-buffer)"
                    " (insert \"red: \")"
                    " (let ((s (svg-create 120 60))) (svg-rectangle s 0 0 120 60 :fill \"#ff0000\") (insert-image (svg-image s)))"
                    " (insert \" after\\nsplash: \")"
                    " (insert-image (create-image (expand-file-name \"images/splash.svg\" data-directory) nil nil :max-width 200))"
                    " (insert \"\\nline three\\npng here\\nlast\\n\")"
                    " (put-image (create-image (expand-file-name \"images/splash.png\" data-directory) nil nil :max-height 40)"
                    "            (save-excursion (goto-char (point-min)) (forward-line 3) (point)))"
                    " (goto-char (point-min))"
                    " (list (display-images-p) (image-size (svg-image (let ((s (svg-create 120 60))) s)) t)"
                    "       (image-size (create-image (expand-file-name \"images/splash.png\" data-directory)) t)))");
                std::printf("  Lisp: %s\n", r.c_str());
                if (r.find("(t (120 . 60)") == std::string::npos) ++bad;
                // the first frame measures and asks for pixels; workers decode them
                for (int round = 0; round < 40; ++round) {
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 5; ++i) app.tick();
                    bool all = !app.model().pictures.empty();
                    for (const auto& [k, p] : app.model().pictures) all = all && (p.handle || p.failed);
                    if (all) break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
                for (int i = 0; i < 30; ++i) app.tick();
                int handles = 0, failed = 0;
                for (const auto& [k, p] : app.model().pictures) handles += p.handle != 0, failed += p.failed;
                const auto* w = eemacs::gui::find_window(app.model().tree, app.model().selected);
                int tall = 0;
                if (w && w->vp.display) tall = w->vp.display->extra_in(0, 10);
                std::printf("  pictures: %d drawn, %d failed; tall lines add %d rows\n", handles, failed, tall);
                if (handles != 3 || failed || tall < 4) ++bad;
                // the red drawing is on screen at its size: ~120x60 pure red pixels
                const auto& fb = app.window().framebuffer();
                const auto px = fb.to_rgba8();
                int red = 0;
                for (std::size_t i = 0; i + 3 < px.size(); i += 4)
                    red += px[i] > 240 && px[i + 1] < 16 && px[i + 2] < 16;
                std::printf("  red pixels: %d (expect ~7200)\n", red);
                if (red < 6000 || red > 8500) ++bad;
                (void)mayag::imageio::write_png(out + "/images.png", px, fb.width(), fb.height());
                // stretches of space and line prefixes (org-indent, tabulated
                // columns): the text after them lands where Emacs puts it
                (void)e.eval("(progn (switch-to-buffer (get-buffer-create \"*space*\")) (erase-buffer)"
                             " (insert \"ab\" (propertize \" \" 'display '(space :align-to 12)) \"cd\\nnext\\n\")"
                             " (setq-local line-prefix \"    \") (goto-char 1))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 10; ++i) app.tick();
                const auto* sw = eemacs::gui::find_window(app.model().tree, app.model().selected);
                const auto* sdm = sw ? sw->vp.display.get() : nullptr;
                // 'c' is buffer column 3; align-to 12 counts from the text area edge, prefix included
                const int ccol = sdm ? sdm->display_col(0, 3) : -1, ncol = sdm ? sdm->display_col(1, 0) : -1;
                std::printf("  space/prefix: 'cd' at display column %d (expect 12), 'next' at %d (expect 4)\n", ccol, ncol);
                if (ccol != 12 || ncol != 4) ++bad;
            }
            if (which == "live-install") {
                // init.el's (use-package X :ensure t) for a missing package: startup
                // doesn't wait; X installs in a child process (this program,
                // --batch-eval), activates, and init.el runs again so :config runs.
                // Needs GNU ELPA; skipped offline.
                if (std::system("timeout 5 curl -sfI https://elpa.gnu.org/packages/ >/dev/null 2>&1") != 0) {
                    std::printf("live-install: skipped, GNU ELPA unreachable\n");
                    return 0;
                }
                const auto pdir = std::filesystem::absolute(std::filesystem::path(out) / "elpa").string();
                std::filesystem::remove_all(pdir);
                const auto init = std::filesystem::absolute(std::filesystem::path(out) / "init.el");
                {
                    std::ofstream f(init);
                    f << "(require 'package)\n(setq package-user-dir \"" << pdir
                      << "\" package-archives '((\"gnu\" . \"https://elpa.gnu.org/packages/\")))\n(package-initialize)\n"
                         "(use-package diminish :ensure t :config (setq eemacs--test-installed (featurep 'diminish)))\n";
                }
                (void)e.eval("(setq eemacs--installer " + eemacs::app::installer_lisp() + ")");
                bool ok = false;
                (void)e.eval("(eemacs-run-init \"" + init.string() + "\" nil)", &ok);
                const auto t0 = std::chrono::steady_clock::now();
                (void)e.eval("(eemacs-install-queued)");
                const auto queued_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                std::string got = "nil";
                for (int i = 0; i < 600 && got != "t"; ++i) {   // up to ~60 s
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    got = e.eval("(bound-and-true-p eemacs--test-installed)");
                }
                const auto echo = e.eval("(current-message)");
                std::printf("  install: started in %.1f ms, :config ran %s, echo %s\n", queued_ms, got.c_str(), echo.c_str());
                if (queued_ms > 50 || got != "t") ++bad;   // never waits; X loads and configures
                std::filesystem::remove_all(pdir);
            }
            if (which == "live-magit") {
                // the real magit (from ~/.emacs.d/elpa, skipped if absent) on a tiny
                // repo: its status buffer draws with its faces; collapsed sections
                // hide whole lines, and the headings after them keep their faces
                const auto repo = std::filesystem::absolute(std::filesystem::path(out) / "mrepo");
                std::filesystem::remove_all(repo);
                std::filesystem::create_directories(repo);
                for (const char* f : {"a.txt", "b.txt", "c.txt"}) std::ofstream(repo / f) << "one\ntwo\nthree\n";
                const std::string sh = "cd '" + repo.string() + "' && git init -q && git config user.name t && git config user.email t@t && git add . && git commit -qm init"
                                       " && printf 'changed\\n' >> a.txt && printf 'changed\\n' >> b.txt && printf 'changed\\n' >> c.txt";
                if (std::system(sh.c_str()) != 0) { std::printf("live-magit: skipped, no git\n"); return 0; }
                const auto has = e.eval("(progn (package-initialize) (if (require 'magit nil t) \"yes\" \"no\"))");
                if (has != "\"yes\"") { std::printf("live-magit: skipped, magit not installed\n"); return 0; }
                (void)e.eval("(progn (delete-other-windows) (magit-status-setup-buffer \"" + repo.string() + "/\")"
                             " (goto-char (point-min)) (magit-section-show-level-2-all) (goto-char (point-min)))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 30; ++i) app.tick();
                const auto snap = e.snapshot();
                const auto* sw = snap->selected_window();
                const auto* sb = sw ? snap->buffer(sw->buffer) : nullptr;
                int headings = 0, styled = 0;
                if (sb && sw)
                    for (int li = 0; li < sb->doc.line_count() && li < 40; ++li) {
                        if (sw->display && sw->display->hidden(li)) continue;
                        const auto line = sb->doc.line(li);
                        if (!line.starts_with("modified")) continue;
                        ++headings;
                        for (const auto& sp : sb->doc.syntax(li)) if (sp.face) { ++styled; break; }
                    }
                std::printf("  magit: %s, %d file headings shown, %d with magit's face, frame-state errors %s\n",
                            sb ? sb->name.c_str() : "?", headings, styled, e.eval("eemacs--state-errors").c_str());
                if (headings != 3 || styled != 3 || e.eval("eemacs--state-errors") != "nil") ++bad;
                const auto& fbm = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/magit.png", fbm.to_rgba8(), fbm.width(), fbm.height());
                // transient (magit's key menus): `?' opens magit-dispatch in a bottom
                // side window (display-buffer-in-side-window splits the root window)
                (void)e.eval("(eemacs-set-profile 'emacs 'pc)");
                (void)e.wait_for(e.keys("?"));
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 20; ++i) app.tick();
                bool menu = false;
                eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) {
                    menu = menu || x.buffer.name == " *transient*";
                });
                const auto techo = e.eval("(current-message)");
                std::printf("  transient: menu %s, echo %s\n", menu ? "shown" : "MISSING", techo.c_str());
                if (!menu || techo.find("not a live window") != std::string::npos) ++bad;
                const auto& fbt = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/transient.png", fbt.to_rgba8(), fbt.width(), fbt.height());
                (void)e.keys("C-g");
                // commit: stage the file, `c c' opens COMMIT_EDITMSG through
                // with-editor (git runs, calls back into this Emacs), type, C-c C-c
                const auto settle_for = [&](int ms, const std::string& until) {
                    for (int i = 0; i < ms / 20; ++i) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(20));
                        app.send(eemacs::app::EngineFrame{});
                        app.tick();
                        if (!until.empty() && e.eval(until) == "t") return true;
                    }
                    return until.empty();
                };
                (void)e.eval("(let ((b (magit-get-mode-buffer 'magit-status-mode))) (delete-other-windows) (switch-to-buffer b) (magit-refresh) (goto-char (point-min)) (re-search-forward \"^modified\" nil t) (beginning-of-line))");
                (void)e.wait_for(e.keys("s"));
                (void)e.wait_for(e.keys("c c"));
                const bool editor = settle_for(5000, "(and (get-buffer \"COMMIT_EDITMSG\") (eq (window-buffer (selected-window)) (get-buffer \"COMMIT_EDITMSG\")) t)");
                (void)e.wait_for(e.type("From the test"));
                (void)e.wait_for(e.keys("C-c C-c"));
                const bool committed = settle_for(5000, "(and (equal (magit-git-string \"log\" \"-1\" \"--format=%s\") \"From the test\") t)");
                std::printf("  commit: editor %s, committed %s\n", editor ? "opened" : "MISSING", committed ? "yes" : "NO");
                if (!editor || !committed) ++bad;
                // discard: `k' asks (y-or-n-p) while the magit window stays the one
                // the frame shows selected (minibuffer-selected-window), `y' discards
                std::ofstream(repo / "a.txt", std::ios::app) << "scratch\n";
                (void)e.eval("(let ((b (magit-get-mode-buffer 'magit-status-mode))) (delete-other-windows) (switch-to-buffer b) (magit-refresh) (goto-char (point-min)) (re-search-forward \"^modified\" nil t) (beginning-of-line))");
                (void)e.wait_for(e.keys("k"));
                settle_for(200, "");
                const auto asked = e.eval("(list (and (active-minibuffer-window) t) (buffer-name (window-buffer (minibuffer-selected-window))))");
                const bool sel_ok = app.model().snapshot && app.model().snapshot->selected_window() &&
                                    app.model().snapshot->buffer(app.model().snapshot->selected_window()->buffer)->name.starts_with("magit:");
                (void)e.wait_for(e.keys("y"));
                const bool discarded = settle_for(3000, "(and (not (member \"a.txt\" (magit-unstaged-files))) t)");
                std::printf("  discard: asked %s, magit window selected %d, discarded %d\n", asked.c_str(), sel_ok, discarded);
                if (asked.find("(t \"magit:") != 0 || !sel_ok || !discarded) ++bad;
            }
            if (which == "live-packages") {
                // real third-party UIs (from $EEMACS_PACKAGES, default
                // /tmp/eemacs-pkgs; skipped if absent): vertico + marginalia in the
                // minibuffer, corfu's child-frame popup at point
                const char* env = std::getenv("EEMACS_PACKAGES");
                const std::string dir = env ? env : "/tmp/eemacs-pkgs";
                const auto has = e.eval("(progn (setq package-user-dir \"" + dir + "\") (package-initialize)"
                                        " (if (and (require 'vertico nil t) (require 'marginalia nil t) (require 'corfu nil t)) \"yes\" \"no\"))");
                if (has != "\"yes\"") { std::printf("live-packages: skipped, vertico/marginalia/corfu not in %s\n", dir.c_str()); return 0; }
                (void)e.eval("(progn (vertico-mode 1) (marginalia-mode 1) (setq corfu-auto t corfu-auto-delay 0 corfu-auto-prefix 2)"
                             " (global-corfu-mode 1) (delete-other-windows) (switch-to-buffer (get-buffer-create \"pk.el\"))"
                             " (emacs-lisp-mode) (erase-buffer) (insert \"(defun f ()\\n  \"))");
                // corfu: typing a prefix pops its child frame up under point
                e.wait_for(e.type("(with-cur"));
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 20; ++i) app.tick();
                const auto& mm = app.model();
                const auto lisp_pt = e.eval("(posn-col-row (posn-at-point))");
                const bool popup = !mm.child_frames.empty();
                const auto* cf = popup ? &mm.child_frames.front() : nullptr;
                std::printf("  corfu: point at %s, popup %s (anchor %d, %d,%d)\n", lisp_pt.c_str(), popup ? "shown" : "MISSING",
                            cf ? cf->anchor : -1, cf ? cf->dx : -1, cf ? cf->dy : -1);
                // under point: the line below, starting at or left of point's column
                if (!cf || cf->anchor != std::to_underlying(mm.selected) || cf->dy != 2 || cf->dx > 11) ++bad;
                const auto& fb1 = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/corfu.png", fb1.to_rgba8(), fb1.width(), fb1.height());
                (void)e.eval("(corfu-quit)");
                // vertico + marginalia: annotations aligned to the frame's width
                e.wait_for(e.keys("M-x"));
                e.wait_for(e.type("split"));
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 20; ++i) app.tick();
                const auto r = e.eval("(let ((l (car (eemacs--minibuffer-lines)))) (list (length l) (frame-width) (cl-count-if (lambda (s) (= (string-width s) (frame-width))) l)))");
                std::printf("  vertico: (lines frame-width full-width-lines) %s\n", r.c_str());
                // every candidate row spans the frame (aligned annotations, extended highlight)
                int lines = 0, width = 0, full = 0;
                if (std::sscanf(r.c_str(), "(%d %d %d)", &lines, &width, &full) != 3 || lines < 5 || width < 100 || full < lines - 2) ++bad;
                const auto& fb2 = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/vertico.png", fb2.to_rgba8(), fb2.width(), fb2.height());
                (void)e.keys("C-g");
                // dashboard + doom-modeline, through GNU's startup order: after-init-hook
                // builds it, emacs-startup-hook shows it; its banner centres on the
                // text area; a special-mode app buffer: no line numbers
                if (e.eval("(and (require 'dashboard nil t) (require 'doom-modeline nil t) t)") == "t") {
                    (void)e.eval("(progn (eemacs--before-init nil) (doom-modeline-mode 1) (dashboard-setup-startup-hook)"
                                 " (eemacs--after-init) (eemacs-start \"" + out + "\" nil))");
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 20; ++i) app.tick();
                    const auto& mm = app.model();
                    const auto* dw = eemacs::gui::find_window(mm.tree, mm.selected);
                    const auto banner = e.eval("(with-current-buffer \"*dashboard*\" (goto-char 1) (forward-line 2)"
                                               " (eemacs--space-of (get-text-property 0 'display (get-text-property (point) 'line-prefix)) (point)))");
                    std::printf("  dashboard: shown %d, own mode line %d, app buffer %d, banner indent %s\n",
                                dw && dw->buffer.name == "*dashboard*", dw && dw->lisp_mode_line.has_value(),
                                dw && dw->app_buffer, banner.c_str());
                    if (!dw || dw->buffer.name != "*dashboard*" || !dw->lisp_mode_line || !dw->app_buffer) ++bad;
                    if (banner == "nil" || banner == "0") ++bad;   // centred: well right of the edge
                    const auto& fb3 = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/dashboard.png", fb3.to_rgba8(), fb3.width(), fb3.height());
                }
                // which-key (built in): its idle timer fires while C-x waits for the
                // next key, and its side window keeps the height Lisp gave it
                (void)e.eval("(progn (setq which-key-idle-delay 0.05) (which-key-mode 1) (delete-other-windows)"
                             " (switch-to-buffer \"pk.el\") (eemacs-set-profile 'emacs 'pc))");
                e.wait_idle();
                (void)e.keys("C-x");
                bool popped = false;
                for (int i = 0; i < 100 && !popped; ++i) {   // up to ~1 s
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    app.send(eemacs::app::EngineFrame{});
                    app.tick();
                    eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) {
                        popped = popped || x.buffer.name == " *which-key*";
                    });
                }
                for (int i = 0; i < 20; ++i) app.tick();
                float wk_h = 0, root_h = 0;
                eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) {
                    const auto it = app.model().text_rects.find(std::to_underlying(x.id));
                    if (it == app.model().text_rects.end()) return;
                    (x.buffer.name == " *which-key*" ? wk_h : root_h) = it->second.extent.target().y;
                });
                std::printf("  which-key: popup %s, %.0f px under %.0f px of text\n", popped ? "shown" : "MISSING", wk_h, root_h);
                if (!popped || wk_h <= 0 || wk_h > root_h * 0.6f) ++bad;   // its own height, not half the frame
                const auto& fb4 = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/which-key.png", fb4.to_rgba8(), fb4.width(), fb4.height());
                (void)e.keys("C-g");
                // posframe: fit-frame-to-buffer sizes it in (text-pixels . N); the
                // GUI floats it sized to its two lines
                if (e.eval("(and (require 'posframe nil t) t)") == "t") {
                    (void)e.eval("(progn (eemacs-set-profile 'beginner 'pc) (posframe-show \" *pf*\" :string \"hello from posframe\\nsecond line\" :position (point)))");
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 20; ++i) app.tick();
                    const auto size = e.eval("(let ((f (buffer-local-value 'posframe--frame (get-buffer \" *pf*\")))) (and (frame-live-p f) (cons (frame-parameter f 'width) (frame-parameter f 'height))))");
                    const auto& kids = app.model().child_frames;
                    std::printf("  posframe: size %s, %zu child frame(s) drawn\n", size.c_str(), kids.size());
                    if (size != "(19 . 2)" || kids.empty()) ++bad;
                    const auto& fb5 = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/posframe.png", fb5.to_rgba8(), fb5.width(), fb5.height());
                    (void)e.eval("(posframe-delete-all)");
                }
                // evil: a bar cursor in insert state (the buffer's own cursor-type) and
                // its <I> tag in the mode line it edits in place
                if (e.eval("(and (require 'evil nil t) t)") == "t") {
                    (void)e.eval("(progn (when (bound-and-true-p doom-modeline-mode) (doom-modeline-mode -1)) (setq-default mode-line-format eemacs--stock-mode-line) (eemacs-set-profile 'emacs 'pc) (delete-other-windows) (switch-to-buffer \"pk.el\") (kill-local-variable 'mode-line-format) (evil-local-mode 1) (evil-insert-state))");
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 10; ++i) app.tick();
                    const auto& em = app.model();
                    const auto* ew = eemacs::gui::find_window(em.tree, em.selected);
                    const bool bar = ew && ew->caret == eemacs::gui::Look::Caret::bar;
                    const bool tag = ew && ew->lisp_mode_line && ew->lisp_mode_line->text.find("<I>") != std::string::npos;
                    std::printf("  evil: bar cursor %d, <I> in the mode line %d\n", bar, tag);
                    if (!bar || !tag) ++bad;
                    (void)e.eval("(progn (evil-local-mode -1) (kill-local-variable 'cursor-type))");
                }
                // vertico-posframe: the minibuffer in a child frame, not the echo area
                if (e.eval("(and (require 'vertico-posframe nil t) t)") == "t") {
                    (void)e.eval("(vertico-posframe-mode 1)");
                    (void)e.keys("M-x");
                    e.wait_for(e.type("split"));
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 20; ++i) app.tick();
                    const auto mb = e.snapshot()->minibuffer;
                    bool drawn = false;
                    for (const auto& cf : app.model().child_frames) drawn = drawn || cf.window.lisp_lines.has_value();
                    std::printf("  vertico-posframe: shown in %d, drawn in a child frame %d\n", mb ? mb->shown_in : 0, drawn);
                    if (!mb || mb->shown_in <= 0 || !drawn) ++bad;
                    const auto& fb6 = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/vertico-posframe.png", fb6.to_rgba8(), fb6.width(), fb6.height());
                    (void)e.keys("C-g");
                    (void)e.eval("(vertico-posframe-mode -1)");
                }
                const auto errs = e.eval("eemacs--state-errors");
                if (errs != "nil") { std::printf("  FAIL frame-state errors: %s\n", errs.c_str()); ++bad; }
            }
            if (which == "live-margins") {
                // flymake's own indicator (a before-string displayed in the margin),
                // a diff-hl-style fringe bar, and a right-margin mark on buffer text
                (void)e.eval("(progn (require 'flymake) (delete-other-windows) (switch-to-buffer (get-buffer-create \"*marks*\")) (erase-buffer)"
                             " (insert \"int ok = 1;\\nint bad = ;\\nint added = 2;\\nint note = 3;\\n\") (c-mode) (flymake-mode 1)"
                             " (flymake--highlight-line (flymake-make-diagnostic (current-buffer) 13 24 :error \"expected expression\"))"
                             " (let ((o (make-overlay 25 25))) (overlay-put o 'before-string (propertize \"+\" 'display '(left-fringe vertical-bar diff-added))))"
                             " (put-text-property 41 42 'display '((margin right-margin) \"⚑\"))"
                             " (goto-char 1))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 30; ++i) app.tick();
                const auto snap = e.snapshot();
                const auto* sw = snap->selected_window();
                const auto* sb = sw ? snap->buffer(sw->buffer) : nullptr;
                std::string marks;
                if (sw)
                    for (const auto& mk : sw->marks)
                        marks += std::to_string(mk.line) + (mk.right ? "R" : "L") + (mk.fringe ? "f:" : "m:") + mk.text + " ";
                std::printf("  marks: %s\n", marks.c_str());
                // the text itself carries no inlined "!" any more
                bool inlined = false;
                if (sw && sw->display)
                    for (int li = 0; li < 4; ++li)
                        for (const auto& ed : sw->display->edits(li)) inlined |= ed.text == "!" || ed.text == "+";
                std::printf("  line 1 shows: \"%s\"%s\n", sb ? std::string(sb->doc.line(1)).c_str() : "?", inlined ? " (with an inlined indicator!)" : "");
                if (marks.find("1Lm:\u203c") == std::string::npos || marks.find("2Lf:vertical-bar") == std::string::npos ||
                    marks.find("3Rm:\u2691") == std::string::npos || inlined)
                    ++bad;
                const auto& fb = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/margins.png", fb.to_rgba8(), fb.width(), fb.height());
                // left-margin-width (olivetti, margin-mode git-gutter): the text moves
                // right by that many columns, margin text is drawn in the margin, and
                // a click on a character still lands on it
                (void)e.eval("(progn (setq left-margin-width 6 right-margin-width 4) (set-window-buffer nil (current-buffer)) (goto-char 1))");
                e.wait_idle();
                app.send(eemacs::app::EngineFrame{});
                for (int i = 0; i < 30; ++i) app.tick();
                auto& mm = const_cast<eemacs::app::Model&>(app.model());
                const auto* mw = eemacs::gui::find_window(mm.tree, mm.selected);
                std::printf("  window margins: %d / %d\n", mw ? mw->vp.left_margin : -1, mw ? mw->vp.right_margin : -1);
                if (!mw || mw->vp.left_margin != 6 || mw->vp.right_margin != 4) ++bad;
                const auto it = mm.text_rects.find(std::to_underlying(mm.selected));
                if (mw && it != mm.text_rects.end()) {
                    // click the left part of 'o' in "int ok" (column 4): point goes before it
                    const auto o = it->second.position.target();
                    const mayag::Vec2 at{o.x + eemacs::gui::TextArea::text_x(mw->vp, mm.look) + 4.2f * mm.look.cell_w,
                                         o.y + mm.look.line_h * 0.5f};
                    const auto p = eemacs::gui::TextArea::pos_at(*mw->vp.text, mw->vp.pos, mm.look, {at.x - o.x, at.y - o.y},
                                                                mw->vp.display.get(), mw->vp.left_margin);
                    std::printf("  click in a margined window lands on line %d col %d (expect 0 4)\n", p.line, p.col);
                    if (p.line != 0 || p.col != 4) ++bad;
                }
                const auto& fb2 = app.window().framebuffer();
                (void)mayag::imageio::write_png(out + "/margins-wide.png", fb2.to_rgba8(), fb2.width(), fb2.height());
                // magit's collapsed sections: a margin string on a hidden line isn't shown
                const auto hid = e.eval("(progn (goto-char (point-max)) (insert \"hidden line\\n\")"
                                        " (let ((o (make-overlay (- (point) 12) (- (point) 12)))) (overlay-put o 'before-string"
                                        "   (propertize \"x\" 'display '((margin right-margin) \"3 days\"))))"
                                        " (put-text-property (- (point) 12) (point) 'invisible t)"
                                        " (cl-count-if (lambda (d) (equal (nth 2 (nth 4 d)) \"3 days\")) (eemacs--window-display (selected-window))))");
                std::printf("  margin strings sent from hidden text: %s (expect 0)\n", hid.c_str());
                if (hid != "0") ++bad;
            }
            if (which == "live-toggle") {
                // Emacs Mode on and off by every path a user has (menu, Settings
                // switch, start-page link, chooser), typing and splitting in
                // between; after every step the frame must draw exactly Lisp's
                // windows and buffers, and lay out clean
                auto& mm = const_cast<eemacs::app::Model&>(app.model());
                const auto settle = [&] {
                    e.wait_idle();
                    app.send(eemacs::app::EngineFrame{});
                    for (int i = 0; i < 20; ++i) app.tick();
                };
                const auto check = [&](const char* step) {
                    const auto& m = app.model();
                    std::vector<std::string> frame_bufs;
                    eemacs::gui::for_each_window(m.tree, [&](const eemacs::gui::Window& x) { frame_bufs.push_back(x.buffer.name); });
                    std::vector<std::string> lisp_bufs;
                    for (const auto& w : m.snapshot->windows)
                        if (const auto* b = m.snapshot->buffer(w.buffer)) lisp_bufs.push_back(b->name);
                    const auto issues = mayag::layout::audit(app.tree()).size();
                    const bool sel_ok = std::to_underlying(m.selected) == m.snapshot->selected;
                    const bool ok = frame_bufs == lisp_bufs && issues == 0 && sel_ok && !m.minibuffer;
                    std::string fb;
                    for (const auto& b : frame_bufs) fb += " " + b;
                    std::printf("  %s %-22s %-8s [%s ] tabs=%zu issues=%zu\n", ok ? "ok  " : "FAIL", step,
                                m.profile == eemacs::core::Profile::beginner ? "beginner" : "emacs", fb.c_str(),
                                m.tabs.names.size(), issues);
                    if (!ok) ++bad;
                };
                const auto expect = [&](bool cond, const char* what) {
                    std::printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
                    if (!cond) ++bad;
                };
                const auto lisp_text = [&] { return e.eval("(buffer-substring-no-properties 1 (point-max))"); };
                settle();
                check("start");

                // the first-run chooser: its keys are the window's, never typed into a buffer
                mm.overlay = eemacs::app::overlay::Onboarding{};
                const std::string before = lisp_text();
                app.send(eemacs::app::KeyMsg{key(mayag::Key::q)});   // a letter while it's up: not typed
                app.send(eemacs::app::Typed{"q"});
                app.send(eemacs::app::KeyMsg{key(mayag::Key::down)});
                app.send(eemacs::app::KeyMsg{key(mayag::Key::enter)});
                settle();
                expect(lisp_text() == before && std::holds_alternative<eemacs::app::overlay::None>(app.model().overlay) &&
                           app.model().profile == eemacs::core::Profile::emacs,
                       "chooser by keyboard: Emacs picked, nothing typed into the buffer");
                check("after chooser");
                app.send(eemacs::app::KeyMsg{key(mayag::Key::f10)});
                expect(app.model().open_menu.has_value(), "F10 opens the menu bar");
                app.send(eemacs::app::KeyMsg{key(mayag::Key::escape)});
                settle();
                expect(!app.model().open_menu && lisp_text() == before, "Escape closes it; nothing typed");

                const auto via = [&](int how) {
                    switch (how) {
                        case 0: (void)eemacs::app::run(mm, eemacs::core::Command::toggle_profile); return "menu: Emacs Mode";
                        case 1: eemacs::app::set_setting(mm, eemacs::core::Setting::emacs_mode,
                                                         mm.profile == eemacs::core::Profile::beginner); return "Settings switch";
                        case 2: app.send(eemacs::app::Click{mayag::Clicked{.node = encode(target::ChooserOption{1})}});
                                mm.overlay = eemacs::app::overlay::Onboarding{};
                                app.send(eemacs::app::Click{mayag::Clicked{.node = encode(target::ChooserOption{
                                    static_cast<std::uint8_t>(mm.profile == eemacs::core::Profile::beginner ? 1 : 0)})}});
                                return "chooser click";
                        default: (void)eemacs::app::run(mm, eemacs::core::Command::toggle_profile); return "menu again";
                    }
                };
                for (int how = 0; how < 4; ++how) {
                    const auto was = app.model().profile;
                    const char* path = via(how);
                    settle();
                    expect(app.model().profile != was, path);
                    expect(e.eval("eemacs-beginner") == (app.model().profile == eemacs::core::Profile::beginner ? "t" : "nil"),
                           "  Lisp knows the profile");
                    check("  toggled");
                    app.send(eemacs::app::Typed{"x"});
                    settle();
                    expect(lisp_text().find("x") != std::string::npos, "  typing still edits");
                    const bool easy = app.model().profile == eemacs::core::Profile::beginner;
                    if (easy) {   // Zed's split: Ctrl+\ (Ctrl+X is Cut for a beginner)
                        app.send(eemacs::app::KeyMsg{key(mayag::Key::backslash, true)});
                    } else {      // Emacs: C-x 2
                        app.send(eemacs::app::KeyMsg{key(mayag::Key::x, true)});
                        app.send(eemacs::app::KeyMsg{key(mayag::Key::n2)});
                        app.send(eemacs::app::Typed{"2"});
                    }
                    settle();
                    check(easy ? "  Ctrl+\\ split" : "  C-x 2");
                    expect(app.model().snapshot->windows.size() >= 2, "  the split is Lisp's");
                    (void)eemacs::app::run(mm, eemacs::core::Command::new_tab);   // a workspace
                    settle();
                    check("  new workspace");
                    expect(app.model().tabs.names.size() == 2, "  two workspaces, from tab-bar");
                    app.send(eemacs::app::Click{mayag::Clicked{.node = encode(target::TabClose{1})}});
                    settle();
                    expect(app.model().tabs.names.size() <= 1, "  closed");
                    if (easy) (void)eemacs::app::run(mm, eemacs::core::Command::delete_other_windows);   // View menu
                    else {
                        app.send(eemacs::app::KeyMsg{key(mayag::Key::x, true)});
                        app.send(eemacs::app::Typed{"1"});
                    }
                    settle();
                    check(easy ? "  one pane (menu)" : "  C-x 1");
                    for (int i = 0; i < 30; ++i) app.tick();
                    const auto& fb = app.window().framebuffer();
                    (void)mayag::imageio::write_png(out + "/toggle-" + std::to_string(how) + ".png", fb.to_rgba8(),
                                                    fb.width(), fb.height());
                }
                // the file tabs and breadcrumbs are settings: they survive Lisp's windows changing
                (void)eemacs::app::run(mm, eemacs::core::Command::toggle_tab_line);
                (void)eemacs::app::run(mm, eemacs::core::Command::split_right);
                settle();
                bool none = true;
                eemacs::gui::for_each_window(app.model().tree, [&](const eemacs::gui::Window& x) { none = none && !x.tabs; });
                expect(none, "Tab Line off stays off in a new window");
                (void)eemacs::app::run(mm, eemacs::core::Command::toggle_tab_line);
                settle();
                check("end");
                (void)e.eval("(progn (delete-other-windows) (set-buffer-modified-p nil))");
            }
            for (int i = 0; i < 60; ++i) app.tick();
            const auto& fb = app.window().framebuffer();
            const std::string path = out + "/" + std::string(which) + ".png";
            const bool ok = mayag::imageio::write_png(path, fb.to_rgba8(), fb.width(), fb.height());
            const auto issues = mayag::layout::audit(app.tree());
            std::printf("live      %s  %dx%d  layout issues: %zu\n", path.c_str(), fb.width(), fb.height(), issues.size());
            if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 40).c_str());
            a11y_summary(app.tree());
            return ok && issues.empty() && bad == 0 ? 0 : 1;
        });
    }
#endif

    const auto fonts = eemacs::app::fonts();
    constexpr std::string_view kScenes[] = {"base", "select", "mx", "buffers", "menu", "context", "corfu",
                                            "eldoc", "whichkey", "magit", "split", "light", "emacs", "settings",
                                            "onboarding", "quickopen", "treemenu", "filter", "hover", "hover-error", "hover-change",
                                            "settings-init", "typing", "settings-look", "settings-window", "look", "bare", "bigtype"};
    int failures = 0;
    for (const auto s : kScenes) {
        if (which != "all" && which != s) continue;
        // settings-init: a private config folder whose init.el sets two settings
        const auto init_dir = std::filesystem::temp_directory_path() / "eemacs-snap-config";
        eemacs::app::g_config_path.clear();
        if (s == "settings-init") {
            std::filesystem::remove_all(init_dir);
            std::filesystem::create_directories(init_dir);
            std::ofstream(init_dir / "init.el") << ";;; init.el\n(setq display-line-numbers-type 'relative)\n\n"
                                                   "(global-hl-line-mode -1)\n";
            eemacs::app::g_config_path = init_dir.string();
        }
        mayag::AppConfig cfg;
        cfg.size = {w, h};
        cfg.fonts = fonts;
        cfg.theme = eemacs::gui::themes::eemacs_mocha.chrome;
        failures += mayag::run_headless<eemacs::app::App>(std::move(cfg), [&](auto& app) {
            for (int i = 0; i < 3; ++i) app.tick();   // fonts, layout, scroll measurements settle
            scene(app, s);
            for (int i = 0; i < 60; ++i) app.tick();   // entry springs and theme cross-fades settle
            const auto& fb = app.window().framebuffer();
            const std::string path = out + "/" + std::string(s) + ".png";
            const bool ok = mayag::imageio::write_png(path, fb.to_rgba8(), fb.width(), fb.height());
            const auto issues = mayag::layout::audit(app.tree());
            std::printf("%-9s %s  %dx%d  layout issues: %zu\n", std::string(s).c_str(), path.c_str(), fb.width(),
                        fb.height(), issues.size());
            if (!issues.empty()) std::printf("%s", mayag::layout::format_issues(issues, 40).c_str());
            a11y_summary(app.tree());
            return ok ? 0 : 1;
        });
        if (s == "settings-init") {
            eemacs::app::g_config_path.clear();
            std::filesystem::remove_all(init_dir);
        }
    }
    return failures == 0 ? 0 : 1;
}
