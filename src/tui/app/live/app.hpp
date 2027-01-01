#pragma once
// live — the maya program: the engine behind the terminal frame.

#include <eemacs/core/mouse.hpp>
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
            return outside(m);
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
            pictures().on_ready([bell] { bell->ring(); });
            media_on_ready([bell] { bell->ring(); });
            while (!st.stop_requested())
                if (bell->wait(st)) out.send(EngineFrame{});
            g_engine->set_on_publish({});
            pictures().on_ready({});
            media_on_ready({});
        });
    }

    static Cmd update(Model& m, EngineFrame) {
        if (g_engine) apply_snapshot(m, g_engine->snapshot());
        media_settle(m);
        if (m.snapshot && !m.snapshot->alive) return Cmd::quit(0);   // kill-emacs
        sync_frame_size(m, m.cols, m.lines);   // last frame's text rects
        return outside(m);
    }
    /// What the snapshot asks of the terminal itself. Its window is named for
    /// the project and the file, as the GUI's is (a tab bar, a task switcher
    /// and tmux's status line show it); a kill goes to the system clipboard
    /// (OSC 52: also from the far end of an ssh session).
    static Cmd outside(Model& m) {
        if (!m.snapshot) return {};
        const auto& s = *m.snapshot;
        Cmd out;
        std::string title = g_project ? g_project->name() : std::string("eemacs");
        const auto* v = s.window(s.selected);
        const auto* b = v ? s.buffer(v->buffer) : nullptr;
        if (b && !b->file.empty()) title = b->name + " \u2014 " + title;
        // (a prompt has the keys: the title stays the file's)
        if (((b && !s.minibuffer) || m.title.empty()) && title != m.title) out = Cmd(maya::SetTitle{m.title = title});
        if (s.clipboard_seq != m.clipboard_seq) {
            m.clipboard_seq = s.clipboard_seq;
            out = Cmd::batch(std::move(out), Cmd(maya::WriteClipboard{s.clipboard}));
        }
        return out;
    }
    /// Leaving the terminal saves (where Settings says so); coming back, git and the
    /// folder may have moved under the files: the branch, the change bars and the
    /// panel's tree are read again.
    static Cmd update(Model& m, Focused f) {
        if (!g_engine) return {};
        if (!f.focused) g_engine->post("(eemacs-autosave-focus-lost)");
        else { refresh_vc(m); rescan_project(m); }
        return {};
    }
    static Cmd update(Model& m, Resized r) {
        m.cols = r.cols;
        m.lines = r.lines;
        sync_frame_size(m, m.cols, m.lines);
        return {};
    }
    static Cmd update(Model& m, const Key& k) {
        m.hover.reset();           // typing puts a hover card away
        m.hover_pending.reset();
        if (frame_owns_keys(m)) frame_key(m, k.ev);
        else if (!menu_bar_key(m, k.ev) && !document_key(m, k.ev)) send_key(k.ev);
        return {};
    }
    static Cmd update(Model& m, const Mouse& e) {
        send_mouse(m, e.ev);
        if (const auto seq = hover_moved(m, e.ev))
            return Cmd::after(maya::task_key("hover"), std::chrono::milliseconds(450), Msg{HoverFire{*seq}});
        return {};
    }
    static Cmd update(Model& m, HoverFire h) { hover_fire(m, h.seq); return {}; }
    static Cmd update(Model&, const Paste& p) {
        if (!g_engine || p.text.empty()) return {};
        // lines go in as text: as keys, each Enter would go on with a list and indent
        if (p.text.contains('\n') || p.text.contains('\r')) g_engine->post("(eemacs--pasted " + eemacs::core::mouse::lisp_str(p.text) + ")");
        else g_engine->type(p.text);
        return {};
    }

    static maya::Element view(const Model& m) { return frame(m); }

    static std::optional<Msg> on(const Model&, const maya::KeyEvent& k)    { return Key{k}; }
    static std::optional<Msg> on(const Model&, const maya::MouseEvent& e)  { return Mouse{e}; }
    static std::optional<Msg> on(const Model&, const maya::PasteEvent& e)  { return Paste{e.content}; }
    static std::optional<Msg> on(const Model&, const maya::FocusEvent& f)  { return Focused{f.focused}; }
    static std::optional<Msg> on(const Model&, const maya::ResizeEvent& r) {
        return Resized{r.width.value, r.height.value};
    }
};
static_assert(maya::Program<App>);

} // namespace live
