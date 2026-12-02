#pragma once
// eemacs::app — messages and the reducer.

#include "editor/commands.hpp"

#include <span>

#include <eemacs/core/changes.hpp>
#include <eemacs/core/git.hpp>
#include <eemacs/core/layout.hpp>
#include <eemacs/core/project.hpp>

// A Project owns every name its nodes view (a deque: they stay put when it
// moves) and is never changed once scanned (a rescan builds a new one), so a
// scan made on a worker may be shared with the UI thread.
MAYAG_SENDABLE(eemacs::core::Project);
MAYAG_FROZEN(eemacs::core::Project);

namespace eemacs::app {

struct KeyMsg    { mayag::KeyEvent ev; };
struct Typed     { std::string text; };
struct Click     { mayag::Clicked g; };
struct Press     { mayag::Pressed g; };
struct Drag      { mayag::Dragged g; };
struct Wheel     { mayag::Scrolled g; };
struct Enter     { std::uint64_t node; };
struct Dismissed { std::uint64_t node; };   // a click outside an overlay
struct Resized   { mayag::Vec2 size; };
struct Moved     { mayag::Vec2 at; };            // the pointer moved (window coords)
struct HoverFire { std::uint32_t seq; };         // a hover delay ran out
struct Quit      {};
struct Pasted    { std::string text; };       // the clipboard's answer to Paste
struct EngineFrame {};                        // the engine published a new snapshot
struct Focused     { bool focused = true; };  // the window gained / lost focus
/// The project folder and `git status`, read again off the UI thread (on focus).
struct Rescanned   { mayag::Shared<eemacs::core::Project> project; eemacs::core::GitStatus git; };
struct ClipboardIs { std::string text; };     // the OS clipboard, read on focus
/// A Lisp image decoded on a worker (images.hpp), ready to upload; no
/// pixels if mayag couldn't decode it.
struct Decoded     { std::uint64_t key = 0; int w = 0, h = 0; std::optional<mayag::Shared<mayag::ImageData>> pixels; };

using Msg = std::variant<KeyMsg, Typed, Click, Press, Drag, Wheel, Enter, Dismissed, Resized, Moved, HoverFire, Quit, Pasted,
                         EngineFrame, Focused, ClipboardIs, Rescanned, Decoded>;
using Cmd = mayag::Cmd<Msg, mayag::write_clipboard, mayag::read_clipboard, mayag::upload_image>;

[[nodiscard]] Cmd update(Model& m, const KeyMsg& k);
[[nodiscard]] Cmd update(Model& m, const Typed& t);
[[nodiscard]] Cmd update(Model& m, const Click& c);
[[nodiscard]] Cmd update(Model& m, const Press& p);
[[nodiscard]] Cmd update(Model& m, const Drag& d);
[[nodiscard]] Cmd update(Model& m, const Wheel& w);
[[nodiscard]] Cmd update(Model& m, const Enter& e);
[[nodiscard]] Cmd update(Model& m, const Dismissed& d);
[[nodiscard]] Cmd update(Model& m, const Moved& mv);
[[nodiscard]] Cmd update(Model& m, const HoverFire& h);
[[nodiscard]] Cmd update(Model& m, const Pasted& p);
/// The card for a hover target: its problem if one sits under it, else its
/// documentation; nothing for words the bench knows nothing about.
[[nodiscard]] std::optional<Tooltip> hover_card(const Model& m, const HoverTarget& h);
/// Drop the card and any pending delay (a key, a click, a scroll).
inline void clear_hover(Model& m) { m.hover.reset(); m.hover_pending.reset(); }

// Typing (edit.cpp): into the selected window's buffer, replacing a selection.
[[nodiscard]] Cmd type_text(Model& m, std::string_view text);
[[nodiscard]] Cmd newline(Model& m);   // keeps the line's indentation
[[nodiscard]] Cmd indent(Model& m);    // Tab: spaces to the next stop
[[nodiscard]] Cmd delete_char(Model& m, bool forward);
[[nodiscard]] Cmd cut_region(Model& m);   // also to the system clipboard

/// Every surface (menu, M-x, which-key, context menu, keys) funnels here.
[[nodiscard]] Cmd run(Model& m, Command c);
/// Workspace tabs each keep their own window layout: stash the old tab's windows,
/// bring the current tab's back (a new tab starts as one window).
void sync_tab_layout(Model& m);
/// C-x v n (diff-hl-revert-hunk), or the change mark's menu: put the changed lines
/// at `line` of window `id` back as they were (modified hunks only, in the preview).
void revert_change_at(Model& m, WindowId id, int line);
/// After an edit (or its undo): every window showing `b` takes its text, marks and problems.
void show_edit(Model& m, const Buffer& b);
/// C-/ and C-? (undo / undo-redo): step back or forward through the edits.
[[nodiscard]] Cmd undo_or_redo(Model& m, bool redo);
/// The change mark on `line` of window `id`, if there is one.
[[nodiscard]] std::optional<eemacs::core::ChangeKind> change_kind_at(const Model& m, WindowId id, int line);
/// Right-click on a change mark: core's menu as Menu entries, and picking entry `item`.
[[nodiscard]] std::vector<menu::Entry> change_menu_entries(const Model& m, WindowId id, int line);
[[nodiscard]] Cmd activate_change_menu(Model& m, int item);
/// Every tab's window layout, parallel to m.tabs.ids, for custom.el (a tab not
/// shown this session has none); and rebuilding them from what was saved.
[[nodiscard]] std::vector<std::optional<eemacs::core::LayoutNode>> tab_layouts_for_save(const Model& m);
void restore_tab_layouts(Model& m, std::span<const std::optional<eemacs::core::LayoutNode>> saved);
[[nodiscard]] Cmd accept(Model& m);
[[nodiscard]] Cmd activate_menu(Model& m, MenuId id, int i);
/// Item `item` of the project panel's right-click menu for row `row`.
[[nodiscard]] Cmd activate_tree_menu(Model& m, int row, int item);

} // namespace eemacs::app
