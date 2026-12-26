#pragma once
// demo — reducer internals shared by the key and mouse handlers.

#include "demo/commands.hpp"

#include <span>

#include <eemacs/core/changes.hpp>
#include <eemacs/core/layout.hpp>

namespace demo {

/// Do what a command says. Every surface (menu, M-x, which-key, context
/// menu, keys) funnels through here.
[[nodiscard]] Cmd run(Model& m, Command c);

/// Workspace tabs each keep their own window layout: after anything that may have
/// changed the current tab, stash the old tab's windows and bring the new tab's back
/// (a new tab starts as one window). Called once per key / mouse update.
void sync_tab_layout(Model& m);

/// Every tab's window layout, parallel to m.tabs.ids, for custom.el (a tab not
/// shown this session has none); and rebuilding them from what was saved.
[[nodiscard]] std::vector<std::optional<eemacs::core::LayoutNode>> tab_layouts_for_save(const Model& m);
void restore_tab_layouts(Model& m, std::span<const std::optional<eemacs::core::LayoutNode>> saved);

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
/// C-x v ] / [ (diff-hl): the next / previous changed lines from point, wrapping.
void step_through_changes(Model& m, bool forward);
/// C-x v =: what changed in the selected file, in the echo area.
void summarise_changes(Model& m);
/// C-x v n (diff-hl-revert-hunk), or the change mark's menu: put the changed lines
/// at `line` of window `id` back as they were (modified hunks only, in the preview).
void revert_change_at(Model& m, WindowId id, int line);
/// After an edit (or its undo): every window showing `b` takes its text, marks and problems.
void show_edit(Model& m, const Buffer& b);
/// C-/ and C-? (undo / undo-redo): step back or forward through the edits.
[[nodiscard]] Cmd undo_or_redo(Model& m, bool redo);
/// The change mark on `line` of window `id`, if there is one (for its menu and card).
[[nodiscard]] std::optional<eemacs::core::ChangeKind> change_kind_at(const Model& m, WindowId id, int line);
/// Right-click on a change mark: core's menu as Menu entries, and picking entry `item`.
[[nodiscard]] std::vector<menu::Entry> change_menu_entries(const Model& m, WindowId id, int line);
[[nodiscard]] Cmd activate_change_menu(Model& m, int item);

/// Activate entry `i` of the open menu (or the context menu).
[[nodiscard]] Cmd activate_menu(Model& m, MenuId id, int i);

/// The pointer moved without a button: start (or keep) a hover card's delay.
[[nodiscard]] Cmd hover_moved(Model& m);
/// Drop the card and any pending delay (a key, a click, a scroll).
inline void clear_hover(Model& m) { m.hover.reset(); m.hover_pending.reset(); }

// Typing (edit.cpp): into the selected window's buffer, replacing a selection.
[[nodiscard]] Cmd type_text(Model& m, std::string_view text);
[[nodiscard]] Cmd newline(Model& m);   // keeps the line's indentation
[[nodiscard]] Cmd indent(Model& m);    // Tab: spaces to the next stop
[[nodiscard]] Cmd delete_char(Model& m, bool forward);
[[nodiscard]] Cmd cut_region(Model& m);   // also to the system clipboard

} // namespace demo
