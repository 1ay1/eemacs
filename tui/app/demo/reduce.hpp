#pragma once
// demo — reducer internals shared by the key and mouse handlers.

#include "demo/commands.hpp"

namespace demo {

/// Do what a command says. Every surface (menu, M-x, which-key, context
/// menu, keys) funnels through here.
[[nodiscard]] Cmd run(Model& m, Command c);

/// Workspace tabs each keep their own window layout: after anything that may have
/// changed the current tab, stash the old tab's windows and bring the new tab's back
/// (a new tab starts as one window). Called once per key / mouse update.
void sync_tab_layout(Model& m);

/// Close every transient surface (C-g).
void dismiss(Model& m);

/// Select window `id` (focus follows click).
void select_window(Model& m, WindowId id);

/// Keep point visible after scrolling / moving (rows = text-area height).
void clamp_view(Window& w, int rows);
[[nodiscard]] int rows_of(WindowId id);   // last painted text-area height
[[nodiscard]] Window* window(Model& m, WindowId id);

/// Accept the minibuffer's selected candidate.
[[nodiscard]] Cmd accept(Model& m);

/// Problems list entry `index` (for `input`) picked: show its line, point on its word.
void go_to_problem(Model& m, std::string_view input, int index);
/// M-g n / M-g p (F8 / Shift+F8): the next or previous problem from point, wrapping.
void step_through_problems(Model& m, bool forward);

/// Activate entry `i` of the open menu (or the context menu).
[[nodiscard]] Cmd activate_menu(Model& m, MenuId id, int i);

/// The pointer moved without a button: start (or keep) a hover card's delay.
[[nodiscard]] Cmd hover_moved(Model& m);
/// Drop the card and any pending delay (a key, a click, a scroll).
inline void clear_hover(Model& m) { m.hover.reset(); m.hover_pending.reset(); }

} // namespace demo
