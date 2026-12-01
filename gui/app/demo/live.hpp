#pragma once
// demo — live mode: the frame draws the engine (elispp) instead of the test
// bench's sample buffers. VISION.md M2.
//
// The engine owns everything: buffers, point, windows, the minibuffer, the
// keymaps. This side only (1) turns mayag key events into Emacs keys and
// (2) maps each published Snapshot onto the model the widgets already draw:
// Lisp windows become Windows, the window tree becomes Splits, buffers are
// shown through their core::Document (O(1) to share, rows cached by stamp).
// Scrolling stays a frontend matter: a window follows point only when point
// moved, so the wheel can look elsewhere.
//
// Off (g_engine null) in the tests and the snapshot tool, which keep the
// bench; the app turns it on when Emacs Lisp is linked.

#include <eemacs/core/engine_view.hpp>

#include "demo/model.hpp"

namespace demo {

/// The engine the frame draws, when there is one.
inline eemacs::core::EngineLink* g_engine = nullptr;

[[nodiscard]] inline bool live(const Model& m) noexcept { return m.live != nullptr; }

/// A mayag key press as Emacs names it; nullopt when it's a plain printable
/// key (its character arrives as text) or a bare modifier.
[[nodiscard]] std::optional<eemacs::core::Key> emacs_key(const mayag::KeyEvent& k);

/// Draw this snapshot: buffers, windows, layout, echo area, minibuffer.
void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> s);

/// The echo row while the engine runs (its message, or its minibuffer).
[[nodiscard]] EchoState live_echo(const Model& m);
/// A beginner sees a completing minibuffer as the centred palette.
[[nodiscard]] std::optional<Palette> live_palette(const Model& m);

/// The frame's size in character cells, for the engine (what C-v scrolls by).
void send_frame_size(const Model& m);

/// Mouse input in live mode: point and the region are Lisp's, so a press,
/// click or drag in text becomes a Lisp call; the wheel scrolls the view
/// here (a view position isn't buffer state) and tells Lisp the new
/// window-start. Tabs switch and kill buffers. Return false to let the
/// bench handle it (chrome that isn't buffer state: dividers, menus).
bool live_press(Model& m, std::uint64_t node, mayag::Vec2 local, mayag::MouseButton button);
bool live_click(Model& m, std::uint64_t node, mayag::Vec2 local, int count, mayag::MouseButton button);
bool live_drag(Model& m, mayag::Vec2 local);
bool live_wheel(Model& m, std::uint64_t node, mayag::Vec2 delta);

/// A menu item, palette row, page button or toolbar click names a command.
/// In live mode, the ones that are editing (files, buffers, windows, undo,
/// the kill ring, M-x, macros) run in Lisp as `call-interactively` of
/// their symbol, so init.el's remaps and advice apply; the frontend's own
/// (themes, Settings, the profile, chrome toggles) stay here. True if sent.
bool live_command(Model& m, eemacs::core::Command c);

} // namespace demo
