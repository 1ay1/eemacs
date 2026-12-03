#pragma once
// eemacs::app — the mayag Program: model, messages, update, view, input routing.
// One definition, used by the window app, the snapshot tool and the tests.

#include "editor/backend.hpp"
#include "editor/images.hpp"
#include "editor/reduce.hpp"
#include "editor/vcs.hpp"

#include <condition_variable>
#include <mutex>
#include <stop_token>

namespace eemacs::app {

/// A doorbell between threads: ring() from anywhere; wait() returns once
/// it rang (rings while nobody waits coalesce into one) or on stop.
struct Bell {
    std::mutex                  m;
    std::condition_variable_any cv;
    bool                        rung = false;
    void ring() {
        { std::lock_guard lk(m); rung = true; }
        cv.notify_one();
    }
    bool wait(std::stop_token st) {
        std::unique_lock lk(m);
        if (!cv.wait(lk, st, [&] { return rung; })) return false;
        rung = false;
        return true;
    }
};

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
            refresh_git(m);
            apply_snapshot(m, g_engine->snapshot());
            m.sidebar = g_project != nullptr;
            m.prefs.workspace_tabs = 2;
        }
        return {};
    }

    /// Wake the loop whenever the engine publishes. The engine's
    /// hook runs on the Lisp thread and only signals; this stream (jaal's
    /// thread) turns the signal into a message through its Sink.
    static Sub subscribe(const Model& m) {
        if (!on_engine(m)) return Sub::none();
        return Sub::stream("engine", [](mayag::Sink<Msg> out, std::stop_token st) {
            auto bell = std::make_shared<Bell>();
            g_engine->set_on_publish([bell] { bell->ring(); });
            while (!st.stop_requested())
                if (bell->wait(st)) out.send(EngineFrame{});
            g_engine->set_on_publish({});
        });
    }
    static Cmd update(Model& m, const EngineFrame&) {
        if (g_engine) apply_snapshot(m, g_engine->snapshot());
        if (m.snapshot && !m.snapshot->alive) return Cmd::quit();   // kill-emacs
        Cmd pics = decode_wanted(m);
        // a kill in Lisp: the OS clipboard gets it (once)
        if (m.snapshot && m.snapshot->clipboard_seq != m.clipboard_seq) {
            m.clipboard_seq = m.snapshot->clipboard_seq;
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
        if (m.pictures_wanted.empty()) return {};
        std::vector<Cmd> tasks;
        for (auto& [spec, w, h] : m.pictures_wanted)
            tasks.push_back(Cmd::task(
                [](mayag::Sink<Msg> out, std::uint64_t key, std::string type, std::string file, std::string data, int w_, int h_) {
                    eemacs::core::ImageSpec s{.key = key, .type = std::move(type), .file = std::move(file)};
                    if (!data.empty()) s.data = std::make_shared<const std::string>(std::move(data));
                    auto img = decode_image(s, w_, h_);
                    Decoded d{.key = key, .w = w_, .h = h_, .pixels = std::nullopt};
                    if (img.valid()) d.pixels = mayag::Shared<mayag::ImageData>::make(std::move(img));
                    out.send(std::move(d));
                },
                spec.key, spec.type, spec.file, spec.data ? *spec.data : std::string(), w, h));
        m.pictures_wanted.clear();
        return Cmd::batch(std::move(tasks));
    }
    static Cmd update(Model& m, Decoded d) {
        auto& p = m.pictures[{d.key, d.w, d.h}];
        if (!d.pixels) {
            p.failed = true;
            return {};
        }
        p.handle = m.next_picture++;
        if (m.snapshot) apply_snapshot(m, m.snapshot);   // windows pick the texture up
        return mayag::upload(p.handle, std::move(*d.pixels));
    }
    /// The window gained focus: another app may have copied something; Lisp's
    /// yank asks interprogram-paste-function, which will answer with it.
    static Cmd update(Model& m, const Focused& f) {
        if (!on_engine(m) || !f.focused) return {};
        if (g_project) m.branch = g_project->branch();   // one small file read
        if (m.snapshot) apply_snapshot(m, m.snapshot);
        Cmd clip = mayag::ReadClipboard<Msg>{[](std::string s) -> Msg { return ClipboardIs{std::move(s)}; }};
        if (!g_project) return clip;
        // back from another app: files may have changed (git, a build, an
        // editor). Walking the tree and `git status` take tens of ms: a worker
        // does them, and the newest scan wins if focus flickers.
        return Cmd::batch(std::move(clip),
                          Cmd::task(mayag::TaskKey{"rescan"},
                                    [](mayag::Sink<Msg> out, std::string root) {
                                        auto git = eemacs::core::git_status(root);
                                        out.send(Rescanned{mayag::Shared<eemacs::core::Project>::make(eemacs::core::Project::scan(root)),
                                                           std::move(git)});
                                    },
                                    g_project->root().string()));
    }
    static Cmd update(Model& m, Rescanned r) {
        // keep the shared scan alive for as long as g_project points into it
        const auto& p = r.project.get();
        adopt_scan(m, std::shared_ptr<const eemacs::core::Project>(std::make_shared<mayag::Shared<eemacs::core::Project>>(r.project), &p),
                   std::move(r.git));
        if (m.snapshot) apply_snapshot(m, m.snapshot);   // change bars against the new HEAD
        return {};
    }
    static Cmd update(Model&, const ClipboardIs& c) {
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
    template <class M> static Cmd persisted(Model& m, const M& msg) {
        Cmd c = eemacs::app::update(m, msg);
        persist_settings(m);
        return c;
    }

    static Cmd update(Model& m, const KeyMsg& k) {
        // Lisp has the keyboard unless a surface the window runs is up
        if (on_engine(m) && !frame_owns_keys(m, &k.ev)) {
            if (auto key = emacs_key(k.ev)) g_engine->send(*key);
            return {};
        }
        return persisted(m, k);
    }
    static Cmd update(Model& m, const Typed& t) {
        if (on_engine(m)) {
            if (!frame_owns_keys(m)) g_engine->type(t.text);
            else if (m.tree_filter && m.tree_filter->typing) return eemacs::app::update(m, t);   // the panel's filter
            return {};   // a chooser or menu is up: text goes nowhere
        }
        return eemacs::app::update(m, t);
    }
    static Cmd update(Model& m, const Click& c) {
        if (engine_click(m, c.g.node, c.g.local, c.g.count, c.g.button)) return {};
        return persisted(m, c);
    }
    static Cmd update(Model& m, const Press& p) {
        if (engine_press(m, p.g.node, p.g.local, p.g.button, p.g.mods)) return {};
        return persisted(m, p);
    }
    static Cmd update(Model& m, const Drag& d) {
        if (engine_drag(m, d.g.local)) return {};
        return eemacs::app::update(m, d);
    }
    static Cmd update(Model& m, const Wheel& w) {
        if (engine_wheel(m, w.g.node, w.g.delta)) return {};
        return eemacs::app::update(m, w);
    }
    static Cmd update(Model& m, const Enter& e)     { return eemacs::app::update(m, e); }
    static Cmd update(Model& m, const Dismissed& d) { return eemacs::app::update(m, d); }
    static Cmd update(Model& m, const Resized& r)   {
        m.size = r.size;
        send_frame_size(m);
        return {};
    }
    static Cmd update(Model& m, const Moved& mv)    { return eemacs::app::update(m, mv); }
    static Cmd update(Model& m, const HoverFire& h) { return eemacs::app::update(m, h); }
    // the window's close button (and ⌘Q from the Dock / logout): the same as C-q, so unsaved
    // edits ask first; with nothing unsaved it quits
    static Cmd update(Model& m, const Quit&) {
        if (on_engine(m)) {   // the close button: save-buffers-kill-terminal (asks about unsaved files)
            g_engine->post("(call-interactively 'save-buffers-kill-terminal)");
            return {};
        }
        return eemacs::app::run(m, eemacs::core::Command::quit);
    }
    static Cmd update(Model& m, const Pasted& p)    { return persisted(m, p); }

    /// The whole frame is one widget tree. The measured metrics are kept on
    /// the model (mutable, derived) so update() can map clicks to positions.
    static mayag::Node view(const Model& m) {
        const mayag::Ctx& c = mayag::ctx();
        m.look = Look::of(c, current_theme(m), look_prefs(m));
        // measure every text area this frame, so update() can map the pointer
        for_each_window(m.tree, [&](const Window& w) {
            c.track(m.text_rects[std::to_underlying(w.id)], encode(target::TextArea{w.id}));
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
        if (!m.prefs.shadows) t.depth_scale = 0.0f;
        if (!m.prefs.animations) t.motion_scale = 0.0f;
        const float round = m.prefs.corners <= 0 ? 0.0f : m.prefs.corners == 1 ? 1.0f : 1.8f;
        t.radius_small = m.prefs.corners <= 0 ? 1.5f : t.radius_small * round;
        t.radius_medium = m.prefs.corners <= 0 ? 2.0f : t.radius_medium * round;
        t.radius_large = m.prefs.corners <= 0 ? 2.0f : t.radius_large * round;
        return t;
    }

    static std::optional<Msg> on(const Model&, const mayag::KeyEvent& k)   { return KeyMsg{k}; }
    static std::optional<Msg> on(const Model&, const mayag::TextEvent& t)  { return Typed{t.text}; }
    static std::optional<Msg> on(const Model&, const mayag::Clicked& c)    { return Click{c}; }
    static std::optional<Msg> on(const Model&, const mayag::Pressed& p)    { return Press{p}; }
    static std::optional<Msg> on(const Model&, const mayag::Dragged& d)    { return Drag{d}; }
    static std::optional<Msg> on(const Model&, const mayag::Scrolled& s)   { return Wheel{s}; }
    static std::optional<Msg> on(const Model&, const mayag::Entered& e)    { return Enter{e.node}; }
    static std::optional<Msg> on(const Model&, const mayag::Left& l)       { return Dismissed{l.node}; }
    static std::optional<Msg> on(const Model&, const mayag::ResizeEvent& r) { return Resized{r.size}; }
    static std::optional<Msg> on(const Model&, const mayag::MouseMove& mv)  { return Moved{mv.position}; }
    static std::optional<Msg> on(const Model&, const mayag::CloseRequest&) { return Quit{}; }
    static std::optional<Msg> on(const Model&, const mayag::FocusEvent& f) { return Focused{f.focused}; }
};

/// The font stack every mode uses: the platform UI face for chrome, and a
/// real monospace family (JetBrains Mono, ...) for buffers.
[[nodiscard]] std::shared_ptr<mayag::typo::FontStack> fonts();

} // namespace eemacs::app
