#pragma once
// demo — reducer internals shared by the key and mouse handlers.

#include "demo/commands.hpp"

namespace demo {

/// Do what a command says. Every surface (menu, M-x, which-key, context
/// menu, keys) funnels through here.
[[nodiscard]] Cmd run(Model& m, Command c);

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

/// Activate entry `i` of the open menu (or the context menu).
[[nodiscard]] Cmd activate_menu(Model& m, MenuId id, int i);

} // namespace demo
