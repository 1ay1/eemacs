#pragma once
// live — the maya program: the engine behind the terminal frame.

#include <memory>
#include <optional>

#include <maya/host/run.hpp>
#include <maya/runtime.hpp>

#include <eemacs/core/bell.hpp>

#include "live/live.hpp"

namespace live {

struct App {
    using Model = live::Model;
    using Msg   = live::Msg;
    using Cmd   = live::Cmd;
    using Sub   = maya::Sub<Msg>;

    static Cmd init(Model& m) {
        if (g_engine) {
            refresh_vc(m);
            apply_snapshot(m, g_engine->snapshot());
        }
        return {};
    }

    /// Wake the loop whenever the engine publishes: the hook (Lisp's thread)
    /// rings a core::Bell; this stream turns each ring into an EngineFrame.
    static Sub subscribe(const Model&) {
        if (!g_engine) return Sub::none();
        return Sub::stream("engine", [](maya::Sink<Msg> out, std::stop_token st) {
            auto bell = std::make_shared<eemacs::core::Bell>();
            g_engine->set_on_publish([bell] { bell->ring(); });
            while (!st.stop_requested())
                if (bell->wait(st)) out.send(EngineFrame{});
            g_engine->set_on_publish({});
        });
    }

    static Cmd update(Model& m, EngineFrame) {
        if (g_engine) apply_snapshot(m, g_engine->snapshot());
        if (m.snapshot && !m.snapshot->alive) return Cmd::quit(0);   // kill-emacs
        sync_frame_size(m, m.cols, m.lines);   // last frame's text rects
        return {};
    }
    static Cmd update(Model& m, Resized r) {
        m.cols = r.cols;
        m.lines = r.lines;
        sync_frame_size(m, m.cols, m.lines);
        return {};
    }
    static Cmd update(Model& m, const Key& k) {
        if (frame_owns_keys(m)) frame_key(m, k.ev);
        else if (!menu_bar_key(m, k.ev)) send_key(k.ev);
        return {};
    }
    static Cmd update(Model& m, const Mouse& e) { send_mouse(m, e.ev); return {}; }
    static Cmd update(Model&, const Paste& p) {
        if (g_engine && !p.text.empty()) g_engine->type(p.text);
        return {};
    }

    static maya::Element view(const Model& m) { return frame(m); }

    static std::optional<Msg> on(const Model&, const maya::KeyEvent& k)    { return Key{k}; }
    static std::optional<Msg> on(const Model&, const maya::MouseEvent& e)  { return Mouse{e}; }
    static std::optional<Msg> on(const Model&, const maya::PasteEvent& e)  { return Paste{e.content}; }
    static std::optional<Msg> on(const Model&, const maya::ResizeEvent& r) {
        return Resized{r.width.value, r.height.value};
    }
};
static_assert(maya::Program<App>);

} // namespace live
