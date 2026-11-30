#pragma once
// demo — the mayag Program: model, messages, update, view, input routing.
// One definition, used by the window app, the snapshot tool and the tests.

#include "demo/reduce.hpp"

namespace demo {

struct App {
    using Model = demo::Model;
    using Msg   = demo::Msg;
    using Cmd   = demo::Cmd;

    static Cmd init(Model& m) {
        m = initial_model();
        // a saved setup answers the first-run question; the flags override the file
        const bool saved = load_settings(m);
        if (g_start_emacs) set_profile(m, Profile::emacs);
        if (g_start_beginner) set_profile(m, Profile::beginner);
        if (g_first_run && !saved) m.overlay = overlay::Onboarding{};
        return {};
    }

    /// Every input may change a setting; write the file when one did (a
    /// comparison against the last write, so usually nothing happens).
    template <class M> static Cmd persisted(Model& m, const M& msg) {
        Cmd c = demo::update(m, msg);
        persist_settings(m);
        return c;
    }

    static Cmd update(Model& m, const KeyMsg& k)    { return persisted(m, k); }
    static Cmd update(Model& m, const Typed& t)     { return demo::update(m, t); }
    static Cmd update(Model& m, const Click& c)     { return persisted(m, c); }
    static Cmd update(Model& m, const Press& p)     { return persisted(m, p); }
    static Cmd update(Model& m, const Drag& d)      { return demo::update(m, d); }
    static Cmd update(Model& m, const Wheel& w)     { return demo::update(m, w); }
    static Cmd update(Model& m, const Enter& e)     { return demo::update(m, e); }
    static Cmd update(Model& m, const Dismissed& d) { return demo::update(m, d); }
    static Cmd update(Model& m, const Resized& r)   { m.size = r.size; return {}; }
    static Cmd update(Model& m, const Moved& mv)    { return demo::update(m, mv); }
    static Cmd update(Model& m, const HoverFire& h) { return demo::update(m, h); }
    // the window's close button (and ⌘Q from the Dock / logout): the same as C-q, so unsaved
    // edits ask first; with nothing unsaved it quits
    static Cmd update(Model& m, const Quit&)        { return demo::run(m, eemacs::core::Command::quit); }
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
};

/// The font stack every mode uses: the platform UI face for chrome, and a
/// real monospace family (JetBrains Mono, ...) for buffers.
[[nodiscard]] std::shared_ptr<mayag::typo::FontStack> fonts();

} // namespace demo
