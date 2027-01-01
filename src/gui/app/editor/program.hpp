#pragma once
// eemacs::app — the mayag Program: model, messages, update, view, input routing.
// One definition, used by the window app, the snapshot tool and the tests.

#include <eemacs/core/remote.hpp>
#include <eemacs/core/mouse.hpp>

#include "editor/warm.hpp"
#include "editor/backend.hpp"
#include "editor/fonts.hpp"
#include "editor/images.hpp"
#include "editor/reduce.hpp"
#include "editor/shell.hpp"
#include "editor/terminal.hpp"
#include "editor/web.hpp"
#include "editor/web_tab.hpp"
#include "editor/vcs.hpp"
#include "editor/watch.hpp"
#include "editor/documents.hpp"
#include "editor/films.hpp"
#include "editor/players.hpp"
#include "editor/viewers.hpp"
#include "editor/previews.hpp"

#include <eemacs/core/bell.hpp>
#include <eemacs/core/keylat.hpp>

namespace eemacs::app {

/// The engine's doorbell (shared with the terminal frontend).
using Bell = eemacs::core::Bell;

/// Set by the real program: leave now, once Lisp has quit. Tearing down the GPU
/// and waiting for workers (a folder still being read) only keeps a closed
/// window on screen; the OS frees it all at once.
inline void (*g_exit)() = nullptr;

struct App {
    using Model = eemacs::app::Model;
    using Msg   = eemacs::app::Msg;
    using Cmd   = eemacs::app::Cmd;
    using Sub   = mayag::Sub<Msg>;

    static Cmd init(Model& m) {
        m = initial_model();
        // a saved setup answers the first-run question; the flags override the file
        const bool saved = load_settings(m);
        if (g_start_emacs) set_profile(m, Profile::emacs);
        if (g_start_beginner) set_profile(m, Profile::beginner);
        if (g_first_run && !saved) m.overlay = overlay::Onboarding{};   // "I'm new / I know Emacs"
        if (g_engine) {   // the engine owns buffers and windows
            if (g_project) m.branch = g_project->branch();
            g_engine->post("(setq eemacs-has-panels t)");
            g_engine->post("(when (fboundp 'eemacs--pages-drawn) (eemacs--pages-drawn))");
            g_engine->post("(setq eemacs--frontend-answered (car eemacs--frontend-request))");   // this frame says when it has done what Lisp asked
            // a beginner's terminals are the window's own (shell.hpp): Lisp asks for them by name
            if (shell::g_allowed.load() && shell::available()) {
                g_engine->post("(setq eemacs-native-terminal t)");
                g_engine->post("(setq eemacs-native-browser t eemacs-native-player t)");   // and its web pages (web.hpp)
            }
            m.rescan_wanted = g_project != nullptr;
            apply_snapshot(m, g_engine->snapshot());
            m.sidebar = g_project != nullptr;
            m.prefs.workspace_tabs = 2;
        }
        return Cmd::batch(read_wanted(m), text_rendering(m));   // the saved smoothing and weight, from the first frame
    }

    /// Wake the loop whenever the engine publishes. The engine's
    /// hook runs on the Lisp thread and only signals; this stream (a runtime
    /// thread) turns the signal into a message through its Sink.
    static Sub subscribe(const Model& m) {
        if (!on_engine(m)) return Sub::none();
        Sub engine = Sub::stream("engine", [](mayag::Sink<Msg> out, std::stop_token st) {
            auto bell = std::make_shared<Bell>();
            g_engine->set_on_publish([bell] { bell->ring(); });
            while (!st.stop_requested())
                if (bell->wait(st)) out.send(EngineFrame{});
            g_engine->set_on_publish({});
        });
        if (!shell::g_allowed.load() || !shell::available()) return engine;
        // the terminals' readers ring when a program printed something (once until answered)
        Sub pages = Sub::stream("web", [](mayag::Sink<Msg> out, std::stop_token st) {
            auto bell = std::make_shared<Bell>();
            web::on_wake([bell] { bell->ring(); });
            while (!st.stop_requested())
                if (bell->wait(st)) out.send(WebOut{});
            web::on_wake({});
        });
        Sub folders = Sub::stream("folders", [](mayag::Sink<Msg> out, std::stop_token st) {
            watch::run(st, [&] { out.send(RescanNow{}); });
        });
        return Sub::batch(std::move(engine), std::move(pages), std::move(folders), Sub::stream("shells", [](mayag::Sink<Msg> out, std::stop_token st) {
            auto bell = std::make_shared<Bell>();
            shell::on_wake([bell] { bell->ring(); });
            while (!st.stop_requested())
                if (bell->wait(st)) out.send(ShellOut{});
            shell::on_wake({});
        }));
    }
    static Cmd update(Model& m, const EngineFrame&) {
        struct Timed {   // EEMACS_KEYLAT
            std::int64_t woke = eemacs::core::keylat::on() ? eemacs::core::keylat::now() : 0;
            ~Timed() { if (woke) eemacs::core::keylat::folded(woke); }
        } const timed;
        const int asked = m.snapshot ? m.snapshot->frontend_requests : 0;
        const auto was_profile = m.profile;
        if (g_project) m.branch = g_project->branch();   // a checkout from in here; one small file read
        if (g_engine) apply_snapshot(m, g_engine->snapshot());
        if (m.snapshot && !m.snapshot->alive) {   // kill-emacs ran: files and settings are saved
            if (g_exit) g_exit();
            return Cmd::quit();
        }
        Cmd beside = picture_settle(m, true);
        Cmd pics = Cmd::batch(std::move(beside), decode_wanted(m), films_settle(m), media_settle(m), read_wanted(m), terminal_asked(m), terminal_refit(m));
        if (m.calm.held) pics = Cmd::batch(std::move(pics), Cmd::after(mayag::TaskKey{"colours"}, kColoursHold, Msg{ColoursSettle{}}));
        {   // the OS window is named for the project and the file, as other editors' are
            const Window* w = find_window(m.tree, m.selected);
            std::string title = g_project ? g_project->name() : std::string("eemacs");
            if (w && m.snapshot)
                if (const auto* v = m.snapshot->window(std::to_underlying(w->id)))
                    if (const auto* b = m.snapshot->buffer(v->buffer); b && !b->file.empty()) title += " \u2014 " + w->buffer.name;
            if (title != m.title) pics = Cmd::batch(std::move(pics), Cmd(mayag::SetTitle{m.title = title}));
        }
        if (m.snapshot && m.snapshot->frontend_requests != asked) {   // the palette picked one of ours (Choose Theme)
            // what this asks of Lisp in turn (the list of themes) goes ahead of keys typed since the
            // request, which are for it: the engine holds them between these two (engine.cpp awaiting_frame)
            g_engine->post("(setq eemacs--frontend-answering t)");
            pics = Cmd::batch(std::move(pics), run_asked(m, m.snapshot->frontend_command));
            g_engine->post("(setq eemacs--frontend-answering nil eemacs--frontend-answered " + std::to_string(m.snapshot->frontend_requests) + ")");
            persist_settings(m);   // what it chose is kept at once, as a click in Settings is
        }
        if (m.profile != was_profile) persist_settings(m);   // (Lisp switched the profile: the palette's Emacs Mode)
        // a kill in Lisp: the OS clipboard gets it (once)
        if (m.snapshot && m.snapshot->clipboard_seq != m.clipboard_seq) {
            m.clipboard_seq = m.snapshot->clipboard_seq;
            m.clipboard_wordless = false;
            return Cmd::batch(std::move(pics), Cmd(mayag::WriteClipboard{m.snapshot->clipboard}));
        }
        return pics;
    }
    /// Lisp's images: tell the engine how mayag measures them (image-size)
    /// and the cell they're counted in; decode the ones a window now shows,
    /// each on a worker (the frame never waits for pixels).
    static Cmd decode_wanted(Model& m) {
        // the frame in cells (window-body-width, :align-to right/center, C-v):
        // the width the windows' text columns really have on screen (no sidebar,
        // gutter or scroll bar), sent whenever it changes — a resize, a font
        // size, the panel, the first frame
        if (g_engine && m.look.cell_w > 0 && m.look.line_h > 0) {
            float lo = 1e9f, hi = -1e9f;
            for_each_window(m.tree, [&](const Window& w) {
                const auto it = m.text_rects.find(std::to_underlying(w.id));
                if (it == m.text_rects.end() || !it->second.ready()) return;
                const float x = it->second.position.target().x;
                lo = std::min(lo, x);
                hi = std::max(hi, x + it->second.extent.target().x - TextArea::kTextX);
            });
            const float width = hi > lo ? hi - lo : m.size.x;
            const int cols = std::max(10, static_cast<int>(m.size.x / m.look.cell_w));
            const int text = std::min(cols, std::max(10, static_cast<int>(width / m.look.cell_w)));
            const int left = hi > lo ? std::clamp(static_cast<int>(lo / m.look.cell_w), 0, cols - text) : 0;
            const int lines = std::max(4, static_cast<int>(m.size.y / m.look.line_h));
            if (cols != m.frame_cols || lines != m.frame_lines || text != m.text_cols || left != m.text_left) {
                m.frame_cols = cols;
                m.frame_lines = lines;
                m.text_cols = text;
                m.text_left = left;
                send_frame_size(m);
            }
        }
        if (g_engine && (m.image_cell_w != m.look.cell_w || m.image_line_h != m.look.line_h)) {
            m.image_cell_w = m.look.cell_w;
            m.image_line_h = m.look.line_h;
            g_engine->set_image_measure(&measure_image, m.look.cell_w, m.look.line_h);
        }
        std::vector<Cmd> tasks;
        for (const auto id : std::exchange(m.pictures_done, {})) tasks.push_back(Cmd(mayag::ReleaseImage{id}));
        while (auto j = m.picture_turns.next()) m.pictures_wanted.emplace_back(std::move(j->spec), j->w, j->h);
        if (m.pictures_wanted.empty() && tasks.empty()) return {};
        for (auto& [spec, w, h] : m.pictures_wanted)
            tasks.push_back(Cmd::task(
                [](mayag::Sink<Msg> out, std::uint64_t key, std::string type, std::string file, std::string data, std::string ink, std::string ground,
                   int sw, int sh, bool mask, float under, int w_, int h_) {
                    eemacs::core::ImageSpec s{.key = key, .type = std::move(type), .file = std::move(file)};
                    if (!data.empty()) s.data = std::make_shared<const std::string>(std::move(data));
                    s.ink = std::move(ink);
                    s.ground = std::move(ground);
                    s.width = sw;
                    s.height = sh;
                    s.mask = mask;
                    s.under = under;
                    auto img = decode_image(s, w_, h_);
                    Decoded d{.key = key, .w = w_, .h = h_, .pixels = std::nullopt};
                    if (img.valid()) d.pixels = mayag::Shared<mayag::ImageData>::make(std::move(img));
                    out.send(std::move(d));
                },
                spec.key, spec.type, spec.file, spec.data ? *spec.data : std::string(), spec.ink, spec.ground, spec.width, spec.height, spec.mask, spec.under, w, h));
        m.pictures_wanted.clear();
        return Cmd::batch(std::move(tasks));
    }
    static Cmd update(Model& m, Decoded d) {
        const PictureTurns::Key key{d.key, d.w, d.h};
        const bool viewers = m.picture_turns.done(key);
        if (viewers && !m.picture_turns.wanted(key) && picture_slow({static_cast<float>(d.w), static_cast<float>(d.h)})) {
            m.pictures.erase(key);   // (gone past while it was read: a hundred megabytes nobody looks at)
            return decode_wanted(m);
        }
        auto& p = m.pictures[key];
        p.coming = false;
        if (p.version > 0) web::wake();   // a page's canvas: it may have been drawn on again meanwhile
        if (!d.pixels) {
            p.failed = true;
            if (!viewers) return {};
            if (m.snapshot) apply_snapshot(m, m.snapshot);   // (the pane says so)
            return picture_done(m, {});
        }
        if (p.handle != 0) return mayag::upload(p.handle, std::move(*d.pixels));   // (the texture stays, with other pixels)
        p.handle = m.next_picture++;
        const auto handle = p.handle;
        if (m.snapshot) apply_snapshot(m, m.snapshot);   // windows pick the texture up
        Cmd shown = mayag::upload(handle, std::move(*d.pixels));
        Cmd beside = picture_settle(m);   // (it is here: those beside it are read ahead)
        return Cmd::batch(std::move(shown), std::move(beside), decode_wanted(m), films_settle(m));   // (and one that moves begins)
    }
    static Cmd update(Model& m, const PictureNews& n) {
        return picture_done(m, picture_news(m, n));
    }
    /// A picture's pane may show another, or the same turned.
    static Cmd picture_done(Model& m, Cmd done) {
        Cmd beside = picture_settle(m);
        return Cmd::batch(std::move(done), std::move(beside), decode_wanted(m), films_settle(m));
    }
    static Cmd update(Model& m, FilmRead r)       { return film_read(m, std::move(r)); }
    static Cmd update(Model& m, const FilmDue& d) { return film_due(m, d); }
    static Cmd update(Model& m, const InSight& s) {
        m.in_sight = s.seen;
        return films_settle(m);
    }
    /// The window gained focus: another app may have copied something; Lisp's
    /// yank asks interprogram-paste-function, which will answer with it.
    static Cmd update(Model& m, const Focused& f) {
        terminal_focus(m, f.focused);
        if (on_engine(m) && !f.focused && g_engine) g_engine->post("(eemacs-autosave-focus-lost)");   // Save automatically: on focus change
        if (!on_engine(m) || !f.focused) return {};
        if (g_engine && g_project && eemacs::core::remote::place(g_project->root().string())) g_engine->post("(eemacs-remote--check)");
        if (g_project) m.branch = g_project->branch();   // one small file read
        if (m.snapshot) apply_snapshot(m, m.snapshot);
        Cmd clip = mayag::ReadClipboard<Msg>{[](std::string s) -> Msg { return ClipboardIs{std::move(s)}; }};
        if (!g_project) return clip;
        // back from another app: files may have changed (git, a build, an
        // editor): read them again
        m.rescan_wanted = true;
        return Cmd::batch(std::move(clip), read_wanted(m));
    }
    static Cmd update(Model& m, Rescanned r) {
        if (!r.project.get().read()) {   // its server is away: what was known is still shown
            m.rescanning = false;
            return {};
        }
        m.rescanning = false;
        if (g_project) m.branch = g_project->branch();
        // keep the shared scan alive for as long as g_project points into it
        const auto& p = r.project.get();
        adopt_scan(m, std::shared_ptr<const eemacs::core::Project>(std::make_shared<mayag::Shared<eemacs::core::Project>>(r.project), &p),
                   std::move(r.git));
        if (g_project) m.branch = g_project->branch();   // (a server's comes with the scan)
        if (m.reveal.empty() && !std::exchange(m.whole_tree, true)) m.reveal = m.shown_file;   // its folders weren't read yet
        if (!m.reveal.empty()) reveal_in_tree(m, std::exchange(m.reveal, {}));   // the file New File / Rename made
        if (m.snapshot) apply_snapshot(m, m.snapshot);   // change bars against the new HEAD
        return read_wanted(m);
    }
    static Cmd update(Model& m, HeadsRead r) {
        --m.heads_reading;
        bool changed = false;
        for (auto& f : r.files) changed |= m.bars.adopt_head(r.generation, f.rel, std::move(f.lines));
        if (changed && m.snapshot) apply_snapshot(m, m.snapshot);
        return read_wanted(m);
    }
    static Cmd update(Model& m, const Diffed& d) {
        --m.heads_reading;
        m.diffing = false;
        m.bars.adopt_diff(d.diff.get());
        if (m.snapshot) apply_snapshot(m, m.snapshot);   // shows them, or asks again if the text moved on
        return read_wanted(m);
    }
    static Cmd update(Model& m, const ClipboardIs& c) {
        m.clipboard_wordless = c.text.empty();   // (a picture, maybe: document_key)
        if (g_engine) {
            std::string s = "(eemacs-clipboard-changed \"";
            for (const char ch : c.text) {
                if (ch == '"' || ch == '\\') s += '\\';
                s += ch;
            }
            g_engine->post(s + "\")");
        }
        return {};
    }

    /// Every input may change a setting; write the file when one did (a
    /// comparison against the last write, so usually nothing happens).
    /// Settings › Text smoothing / Text weight: the renderer is told when either
    /// changes (every glyph is drawn again).
    static Cmd text_rendering(Model& m) {
        std::vector<Cmd> out;
        if (const int lcd = look_opt(m, eemacs::core::Setting::text_smoothing); lcd != m.text_lcd_told) {
            if (m.text_lcd_told >= 0 || lcd != 0) out.push_back(Cmd{mayag::SetTextLcd{static_cast<std::uint8_t>(lcd != 0 ? 1 : 0)}});
            m.text_lcd_told = lcd;
        }
        if (const int thin = look_opt(m, eemacs::core::Setting::text_weight); thin != m.text_thin_told) {
            if (m.text_thin_told >= 0 || thin != 0) out.push_back(Cmd{mayag::SetTextLook{thin != 0}});
            m.text_thin_told = thin;
        }
        return Cmd::batch(std::move(out));
    }
    template <class M> static Cmd persisted(Model& m, const M& msg) {
        Cmd c = eemacs::app::update(m, msg);
        persist_settings(m);
        // Settings › Code font: read off the UI thread, drawn from the frame it lands in
        if (auto family = code_font_wanted(m.prefs.code_font))
            c = Cmd::batch(std::move(c), Cmd{mayag::LoadFont<Msg>{mayag::FontFamily::mono, std::move(*family), true,
                                                                 [](std::string) -> Msg { return FontIn{}; }}});
        c = Cmd::batch(std::move(c), text_rendering(m));
        // Settings › Interface font: the same, for the chrome
        if (auto family = ui_font_wanted(look_opt(m, eemacs::core::Setting::ui_font)))
            c = Cmd::batch(std::move(c), Cmd{mayag::LoadFont<Msg>{mayag::FontFamily::ui, std::move(*family), true,
                                                                 [](std::string) -> Msg { return FontIn{}; }}});
        return c;
    }
    static Cmd update(Model& m, const FontIn&) {
        if (g_engine) g_engine->post("(ignore)");   // a new cell width: its next frame measures the columns again
        return terminal_refit(m, true);
    }
    static Cmd update(Model& m, const WebOut&) {
        Cmd c = Cmd::batch(web_settle(m), pages_settle(m), media_settle(m));
        return Cmd::batch(std::move(c), decode_wanted(m));
    }
    static Cmd update(Model& m, const ShellOut&) {
        Cmd settle = terminal_settle(m);
        // a command in the terminal (touch, git, a build) makes and removes
        // files: the panel reads the folder again once it pauses, a second
        // apart at least. (Each output starts the wait again, so the last
        // one's files are never missed.)
        if (!g_project) return settle;
        using namespace std::chrono;
        const auto since = duration_cast<milliseconds>(steady_clock::now() - m.shell_rescan);
        const auto wait = std::max(milliseconds(350), milliseconds(1000) - since);
        return Cmd::batch(std::move(settle), Cmd::after(mayag::TaskKey{"rescan-after-shell"}, wait, Msg{RescanNow{}}));
    }
    static Cmd update(Model& m, const RescanNow&) {
        m.shell_rescan = std::chrono::steady_clock::now();
        m.rescan_wanted = true;
        return read_wanted(m);
    }
    static Cmd update(Model& m, const FilesDropped& d) {
        std::optional<WindowId> on;
        for_each_window(m.tree, [&](const Window& w) {
            const auto it = m.pane_rects.find(std::to_underlying(w.id));
            if (it == m.pane_rects.end() || !it->second.ready()) return;
            const mayag::Vec2 o = it->second.position.target(), s = it->second.extent.target();
            if (d.at.x >= o.x && d.at.x < o.x + s.x && d.at.y >= o.y && d.at.y < o.y + s.y) on = w.id;
        });
        if (auto done = on ? media_drop(m, *on, d.paths) : std::nullopt) return std::move(*done);
        if ((on && terminal_drop(m, *on, d.paths)) || !g_engine) return {};
        std::string files = "(list";
        for (const auto& p : d.paths) files += " " + eemacs::core::mouse::lisp_str(p);
        files += ")";
        if (const auto dir = on ? std::nullopt : folder_at(m, d.at)) {   // on the project panel: into that folder
            g_engine->post("(eemacs-panel-drop-files " + files + " " + eemacs::core::mouse::lisp_str(*dir + "/") + ")");
            return {};
        }
        g_engine->post("(eemacs-drop-files " + files + " " + (on ? std::to_string(std::to_underlying(*on)) : std::string("nil")) + ")");
        return {};
    }
    static Cmd update(Model& m, const ShellPaste& p) {
        if (document_paste(m, p) || pages_paste(m, p)) return {};
        terminal_paste(m, p);
        return {};
    }

    /// Lisp has a key it hasn't dealt with: the frame on screen is from before it.
    [[nodiscard]] static bool lisp_behind(const Model& m) {
        return g_engine && m.snapshot && m.snapshot->seq < g_engine->keys_sent();
    }
    static Cmd update(Model& m, const KeyMsg& k) {
        ++m.typed.count;
        warm_touch();   // the processor stays at speed while keys arrive (warm.hpp)
        m.said.reset();
        if (m.tab_drag && m.tab_drag->moved) {   // a drag in flight: Escape calls it off (and no key types under it)
            if (k.ev.key == mayag::Key::escape) m.tab_drag.reset();
            return {};
        }
        if (!m.theme_browse.typing) m.hover_theme.reset();   // a theme tried on with the pointer: a key ends it
        // the project panel had the keys and this isn't one of its: they are the file's again
        m.tree_released = false;
        if (tree_has_keys(m) && !tree_owns_key(m, k.ev) && emacs_key(k.ev)) m.tree_cursor.reset(), m.tree_released = true;
        // Lisp has the keyboard unless a surface the window runs is up
        if (on_engine(m) && !frame_owns_keys(m, &k.ev)) {
            // (a key Lisp hasn't dealt with yet may be opening a prompt, the palette: what is typed
            // after it is that prompt's, not the terminal's or the page's, though the frame drawn
            // doesn't show it yet)
            if (!lisp_behind(m)) {
                if (auto done = terminal_key(m, k.ev)) return std::move(*done);   // a terminal's keys go to its program
                if (auto done = web_key(m, k.ev)) return std::move(*done);        // a web page's to the page
                if (auto done = document_key(m, k.ev)) return std::move(*done);   // a document's: what is selected on it
                if (auto done = media_key(m, k.ev)) return std::move(*done);      // a film's, a song's
                if (auto done = picture_key(m, k.ev)) return picture_done(m, std::move(*done));    // the pictures beside one
                if (auto done = preview_key(m, k.ev)) return std::move(*done);    // a table's cells, a PDF's pages
            }
            // Ctrl+[ outdents (Zed's, beside Ctrl+]); to Emacs that key is Escape, the start of other
            // keys, so a beginner's goes as the Shift+Tab that does the same
            mayag::KeyEvent ev = k.ev;
            if (beginner(m) && ev.key == mayag::Key::bracket_left && ev.mods.ctrl && !ev.mods.alt && !ev.mods.shift && !ev.mods.super) {
                ev.key = mayag::Key::tab;
                ev.mods.ctrl = false;
                ev.mods.shift = true;
            }
            // (Ctrl+. with a problem's card up is about that problem, wherever the cursor is)
            if (beginner(m) && ev.key == mayag::Key::period && ev.mods.ctrl && !ev.mods.alt && !ev.mods.shift && !ev.mods.super && fix_hovered(m)) return {};
            if (auto key = emacs_key(ev)) {
                clear_hover(m);   // a card about what was pointed at: typing has moved on
                m.menu_by_key = true;
                key_to_lisp(m, ev, *key);
            }
            return {};
        }
        return persisted(m, k);
    }
    static Cmd update(Model& m, const Typed& t) {
        ++m.typed.count;
        if (on_engine(m)) {
            if (!frame_owns_keys(m)) {
                if (!lisp_behind(m) && film_text(m, t.text)) return films_settle(m);
                if (auto done = lisp_behind(m) ? std::nullopt : media_text(m, t.text)) return std::move(*done);
                if (!lisp_behind(m) && pages_text(m, t.text)) return {};
                if (auto done = lisp_behind(m) ? std::nullopt : picture_text(m, t.text)) return picture_done(m, std::move(*done));
                if (lisp_behind(m) || (!terminal_text(m, t.text) && !web_text(m, t.text))) type_to_lisp(m, t.text);
            }
            else if ((m.tree_filter && m.tree_filter->typing) || m.theme_browse.typing || tree_has_keys(m)) return eemacs::app::update(m, t);   // the panel's filter and rows, Settings' theme search
            return {};   // a chooser or menu is up: text goes nowhere
        }
        return eemacs::app::update(m, t);
    }
    static Cmd update(Model& m, const Click& c) {
        if (terminal_at(m, c.g.node) || web_at(m, c.g.node)) return {};   // its press and release said it all
        if (terminal_find_click(m, c.g.node)) return {};
        if (const auto t = decode(c.g.node); t && std::holds_alternative<target::MenuItem>(*t)) m.menu_scroll->offset = {};   // (a submenu takes its place)
        // the project panel: a click looks at a file (a preview tab), a double click opens it to stay
        if (const auto t = decode(c.g.node); t && c.g.count == 2 && g_engine && std::holds_alternative<target::SidebarRow>(*t))
            g_engine->post("(setq eemacs--keep-next t)");
        if (const auto t = decode(c.g.node); t && on_engine(m)) {
            if (auto done = media_click(m, *t, c.g.count, c.g.button)) return std::move(*done);
            if (auto done = picture_click(m, *t, c.g.button)) return picture_done(m, std::move(*done));
        }
        if (engine_click(m, c.g.node, c.g.local, c.g.count, c.g.button)) return films_settle(m);
        return persisted(m, c);
    }
    static Cmd update(Model& m, const Press& p) {
        ++m.typed.count;
        m.said.reset();
        // a press anywhere but on the project panel's rows takes the keys from it
        if (const auto t = decode(p.g.node); !t || !std::holds_alternative<target::SidebarRow>(*t)) m.tree_cursor.reset();
        // a menu this opens stays here (a submenu, in its menu's place)
        if (const auto t = decode(p.g.node); !t || !std::holds_alternative<target::MenuItem>(*t)) m.menu_at = m.pointer, m.menu_by_key = false, m.menu_scroll->offset = {};
        m.tab_drag.reset();
        m.tab_rects.clear();
        if (const auto t = decode(p.g.node); t && p.g.button == mayag::MouseButton::left && beginner(m) && g_engine) {
            // what can be dragged to a pane: a file's tab, and a file in the project panel
            if (const auto* bt = std::get_if<target::BufferTab>(&*t)) {
                if (const Window* w = find_window(m.tree, bt->window); w && w->tabs && bt->index < w->tabs->size())
                    m.tab_drag = Model::TabDrag{bt->window, (*w->tabs)[bt->index].name, false};
            } else if (const auto* row = std::get_if<target::SidebarRow>(&*t); row && g_project) {
                const auto rows = visible_tree(m);
                if (row->index < rows.size())
                    if (const auto i = static_cast<std::size_t>(rows[row->index]); !project_tree()[i].dir)
                        m.tab_drag = Model::TabDrag{WindowId{}, std::string(project_tree()[i].name), false, g_project->absolute(i).string()};
            }
        }
        m.grab = grab::None{};
        // a chord waiting for its second key (Ctrl+K ...) ends with a click, as with Escape
        if (on_engine(m) && beginner(m) && g_engine) g_engine->post("(when (fboundp 'eemacs--end-chord) (eemacs--end-chord))");
        if (auto done = terminal_press(m, p.g)) return std::move(*done);
        if (web_press(m, p.g)) return {};
        if (const auto t = decode(p.g.node); t && on_engine(m) && media_press(m, *t, p.g.local, p.g.button)) return {};
        if (engine_press(m, p.g.node, p.g.local, p.g.button, p.g.mods)) return films_settle(m);
        return persisted(m, p);
    }
    static Cmd update(Model& m, const Release& r) {
        // what a press grabbed is let go: a later drag must not move it again
        const bool sized = std::holds_alternative<grab::PanelEdge>(m.grab);
        const auto* seam = std::get_if<grab::Seam>(&m.grab);
        const std::optional<SplitId> parted = seam ? std::optional<SplitId>(seam->split) : std::nullopt;
        m.grab = grab::None{};
        const bool dragged = std::exchange(m.picture_drag, std::nullopt).has_value();
        m.doc_drag.reset();
        pages_release(m);
        m.preview_drag.reset();
        if (dragged) return picture_settle(m);   // (another part of it is in sight)
        if (sized) persist_settings(m);   // the panel's new width is kept
        if (parted) send_pane_sizes(m, *parted);
        if (auto done = terminal_release(m, r.g)) return std::move(*done);
        if (web_release(m, r.g) || media_release(m)) return {};
        // a tab let go over another pane moves there; near a pane's right or bottom edge it gets a pane of its own
        // (a file from the project panel opens there)
        if (const auto drop = tab_drop(m); drop && g_engine) {
            using eemacs::core::mouse::lisp_str;
            const std::string_view side = DropZone::side(drop->where);
            const std::string edge = side.empty() ? "nil" : "'" + std::string(side);
            const std::string to = std::to_string(std::to_underlying(drop->to));
            if (!m.tab_drag->path.empty() && terminal_drop(m, drop->to, {m.tab_drag->path})) {}
            else if (!m.tab_drag->path.empty())
                g_engine->post("(eemacs-drop-file " + lisp_str(m.tab_drag->path) + " " + to + " " + edge + ")");
            else {
                std::string before = "nil";   // on the tab strip: in front of this tab, or after the last
                if (drop->where == DropZone::Where::strip) {
                    const Window* w = find_window(m.tree, drop->to);
                    before = w && w->tabs && drop->before >= 0 && drop->before < static_cast<int>(w->tabs->size())
                                 ? lisp_str((*w->tabs)[static_cast<std::size_t>(drop->before)].name) : "'end";
                }
                g_engine->post("(eemacs-drop-tab " + std::to_string(std::to_underlying(m.tab_drag->window)) + " " + to + " " +
                               lisp_str(m.tab_drag->name) + " " + edge + " " + before + ")");
            }
        }
        m.tab_drag.reset();
        return {};
    }
    static Cmd update(Model& m, const Drag& d) {
        if (m.tab_drag) {
            if (std::abs(d.g.travel.x()) + std::abs(d.g.travel.y()) > 10) m.tab_drag->moved = true;
            return {};
        }
        if (terminal_drag(m, d.g) || web_drag(m, d.g) || media_drag(m, d.g)) return {};
        if (drag_picture(m, d.g) || document_drag(m, d.g) || preview_drag(m, d.g)) return {};
        if (engine_drag(m, d.g.local)) return {};
        return eemacs::app::update(m, d);
    }
    static Cmd update(Model& m, const Wheel& w) {
        if (terminal_wheel(m, w.g) || web_wheel(m, w.g)) return {};
        if (theme_menu_wheel(m, decode(w.g.node), w.g.delta.y > 0 ? -3 : w.g.delta.y < 0 ? 3 : 0)) return {};   // Settings' theme dropdown
        if (const auto t = decode(w.g.node); t && on_engine(m)) {
            const auto* ta = std::get_if<target::TextArea>(&*t);
            const auto* part = std::get_if<target::MediaPart>(&*t);
            const auto* set = std::get_if<target::MediaSet>(&*t);
            if (auto done = ta || part || set ? media_wheel(m, ta ? ta->window : part ? part->window : set->window, w.g.delta) : std::nullopt) return std::move(*done);
            if (auto done = picture_wheel(m, *t, w.g.delta)) return std::move(*done);
        }
        if (engine_wheel(m, w.g.node, w.g.delta)) return {};
        return eemacs::app::update(m, w);
    }
    static Cmd update(Model& m, const Enter& e)     { return eemacs::app::update(m, e); }
    static Cmd update(Model& m, const SideWheel& w) { m.side_wheel = !w.zoom; m.zoom_wheel = w.zoom; return {}; }
    static Cmd update(Model& m, const Dismissed& d) { return eemacs::app::update(m, d); }
    static Cmd update(Model& m, const Resized& r)   {
        m.size = r.size;
        send_frame_size(m);
        return Cmd::batch(media_resized(m), picture_resized(m), terminal_refit(m));
    }
    static Cmd update(Model& m, const Moved& mv)    {
        web_moved(m, mv.at);
        media_moved(m, mv.at);
        Cmd seen = picture_moved(m, mv.at);
        return Cmd::batch(std::move(seen), eemacs::app::update(m, mv));
    }
    static Cmd update(Model& m, const HoverFire& h) { return eemacs::app::update(m, h); }
    static Cmd update(Model& m, const ColoursSettle& s) { return eemacs::app::update(m, s); }
    // the window's close button (and ⌘Q from the Dock / logout): the same as C-q, so unsaved
    // edits ask first; with nothing unsaved it quits
    static Cmd update(Model& m, const Quit&) {
        if (on_engine(m)) {   // the close button: save-buffers-kill-terminal (asks about unsaved files)
            g_engine->post("(call-interactively (if (fboundp 'eemacs-quit) 'eemacs-quit 'save-buffers-kill-terminal))");
            return {};
        }
        return eemacs::app::run(m, eemacs::core::Command::quit);
    }
    static Cmd update(Model& m, const Pasted& p)    { ++m.typed.count; return persisted(m, p); }

    /// The whole frame is one widget tree. The measured metrics are kept on
    /// the model (mutable, derived) so update() can map clicks to positions.
    static mayag::Node view(const Model& m) {
        const mayag::Ctx& c = mayag::ctx();
        if (m.typed.seen != m.typed.count) m.typed.seen = m.typed.count, m.typed.at = c.time;
        m.look = Look::of(c, current_theme(m), look_prefs(m));
        // measure every text area this frame, so update() can map the pointer
        const bool dragging = m.tab_drag && m.tab_drag->moved;
        c.track(m.sidebar_rect, encode(target::SidebarGround{}));
        for_each_window(m.tree, [&](const Window& w) {
            c.track(m.text_rects[std::to_underlying(w.id)], encode(target::TextArea{w.id}));
            c.track(m.pane_rects[std::to_underlying(w.id)], encode(target::Pane{w.id}));
            // while something is dragged: each tab too, for where among them it would land
            if (dragging && w.tabs && w.tabs->size() < 256)
                for (std::size_t i = 0; i < w.tabs->size(); ++i)
                    c.track(m.tab_rects[(std::uint32_t{std::to_underlying(w.id)} << 8) | static_cast<std::uint32_t>(i)],
                            encode(target::BufferTab{w.id, static_cast<std::uint8_t>(i)}));
        });
        for (const auto& cf : m.child_frames)
            c.track(m.text_rects[std::to_underlying(cf.window.id)], encode(target::TextArea{cf.window.id}));
        return frame(m).view(c);
    }
    /// mayag's chrome palette follows the eemacs theme (window clear colour,
    /// focus rings, tooltips), and the host morphs between themes. Shadows
    /// and Animations are the theme's depth and motion scales.
    static mayag::Theme theme(const Model& m) {
        mayag::Theme t = current_theme(m).chrome;
        t.perceptual_fades = true;   // a 4% wash looks like 4%
        if (!m.prefs.shadows) t.depth_scale = 0.0f;
        if (!m.prefs.animations) t.motion_scale = 0.0f;
        const float round = m.prefs.corners <= 0 ? 0.0f : m.prefs.corners == 1 ? 1.0f : 1.8f;
        t.radius_small = m.prefs.corners <= 0 ? 1.5f : t.radius_small * round;
        t.radius_medium = m.prefs.corners <= 0 ? 2.0f : t.radius_medium * round;
        t.radius_large = m.prefs.corners <= 0 ? 2.0f : t.radius_large * round;
        return t;
    }

    static std::optional<Msg> on(const Model&, const mayag::KeyEvent& k)   { return KeyMsg{k}; }
    static std::optional<Msg> on(const Model& m, const mayag::TextEvent& t) {
        // Alt+C is a key (M-c), sent as one: the letter it would type is not
        // typed too. (A Mac's Option types characters.)
        if (t.mods.alt && m.keymap != mayag::Keymap::mac) return std::nullopt;
        return Typed{t.text};
    }
    static std::optional<Msg> on(const Model&, const mayag::Clicked& c)    { return Click{c}; }
    static std::optional<Msg> on(const Model&, const mayag::Pressed& p)    { return Press{p}; }
    static std::optional<Msg> on(const Model&, const mayag::Dragged& d)    { return Drag{d}; }
    static std::optional<Msg> on(const Model&, const mayag::Released& r)   { return Release{r}; }
    static std::optional<Msg> on(const Model&, const mayag::Scrolled& s)   { return Wheel{s}; }
    // comes before the Scrolled it turns
    static std::optional<Msg> on(const Model&, const mayag::ScrollEvent& e) { return e.mods.shift || e.mods.ctrl ? std::optional<Msg>(SideWheel{.zoom = !e.mods.shift}) : std::nullopt; }
    static std::optional<Msg> on(const Model&, const mayag::Entered& e)    { return Enter{e.node}; }
    static std::optional<Msg> on(const Model&, const mayag::Left& l)       { return Dismissed{l.node}; }
    static std::optional<Msg> on(const Model&, const mayag::ResizeEvent& r) { return Resized{r.size}; }
    static std::optional<Msg> on(const Model&, const mayag::MouseMove& mv)  { return Moved{mv.position}; }
    static std::optional<Msg> on(const Model&, const mayag::CloseRequest&) { return Quit{}; }
    // Ctrl+C in the terminal eemacs was started from, or that terminal closing:
    // the close button, so unsaved edits ask first
    static std::optional<Msg> on(const Model&, const mayag::Signal& s) {
        if (s == mayag::Signal::interrupt || s == mayag::Signal::hangup || s == mayag::Signal::terminate) return Quit{};
        return std::nullopt;
    }
    static std::optional<Msg> on(const Model&, const mayag::FocusEvent& f) { return Focused{f.focused}; }
    static std::optional<Msg> on(const Model&, const mayag::SightEvent& s) { return InSight{s.seen}; }
    static std::optional<Msg> on(const Model&, const mayag::DropEvent& d) {
        return d.paths.empty() ? std::nullopt : std::optional<Msg>(FilesDropped{d.paths, d.position});
    }
};

/// The font stack every mode uses: the platform UI face for chrome, and a
/// real monospace family (JetBrains Mono, ...) for buffers.
[[nodiscard]] std::shared_ptr<mayag::typo::FontStack> fonts();

} // namespace eemacs::app
