#pragma once
// eemacs::app — the terminal panel, between the model and the shells the
// window runs itself (shell.hpp): which window shows one, its keys and its
// mouse, what Lisp asks of it and what it asks of the window.

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "editor/reduce.hpp"

namespace eemacs::app {

/// The terminal window `id` shows, when the window runs it ("" otherwise).
[[nodiscard]] std::string_view terminal_of(const Model& m, WindowId id);
/// The window whose terminal has node `node` (a press, a drag, the wheel).
[[nodiscard]] std::optional<WindowId> terminal_at(const Model& m, std::uint64_t node);
/// view(): draw `w`'s terminal instead of its buffer's text.
void terminal_decorate(const Model& m, Window& w);

/// A key while a terminal has the keyboard. nullopt: the editor's own
/// (Ctrl+` and the like), which Lisp gets as always.
[[nodiscard]] std::optional<Cmd> terminal_key(Model& m, const mayag::KeyEvent& k);
/// Typed text. False: no terminal has the keyboard.
bool terminal_text(Model& m, std::string_view text);

[[nodiscard]] std::optional<Cmd> terminal_press(Model& m, const mayag::Pressed& p);
bool terminal_drag(Model& m, const mayag::Dragged& d);
[[nodiscard]] std::optional<Cmd> terminal_release(Model& m, const mayag::Released& r);
bool terminal_wheel(Model& m, const mayag::Scrolled& s);

/// What Lisp asked of the terminals since the last snapshot (start, end, paste...).
[[nodiscard]] Cmd terminal_asked(Model& m);
/// ShellOut: sizes to apply, programs that ended, a clipboard a program set.
[[nodiscard]] Cmd terminal_settle(Model& m);
void terminal_paste(Model& m, const ShellPaste& p);
/// Find in a terminal (Ctrl+Shift+F there): a click on its bar's buttons,
/// and the bar itself with the window it is over.
bool terminal_find_click(Model& m, std::uint64_t node);
[[nodiscard]] std::optional<std::pair<FindBar, WindowId>> terminal_find_bar(const Model& m);
/// The window gained or lost focus: a program that asked hears of it.
void terminal_focus(Model& m, bool focused);
/// Each terminal's tab as things stand: the program running in it, whether it
/// is working, whether it wants the person (until its terminal is looked at).
void terminal_tabs(Model& m);
/// Files dropped on window `id`: their paths, typed into its terminal. False: it shows none.
bool terminal_drop(Model& m, WindowId id, const std::vector<std::string>& paths);
/// The panes may have moved (a split, the window resized, a panel shown):
/// once they are laid out, each terminal is asked how many cells it holds now.
[[nodiscard]] Cmd terminal_refit(Model& m, bool force = false);

} // namespace eemacs::app
