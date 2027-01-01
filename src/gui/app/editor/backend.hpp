#pragma once
// eemacs::app — the editor's link to its backend. VISION.md: elispp owns
// every buffer, window, keymap and the minibuffer; this window is redisplay
// and input.
//
//   in   mayag key events become Emacs keys (emacs_key); a click, drag or
//        wheel in buffer text becomes a Lisp call (point and the region are
//        Lisp's); a menu item or palette row runs its command in Lisp
//   out  each published core::Snapshot is mapped onto the widget model
//        (apply_snapshot): Lisp windows become Windows, the window tree
//        becomes Splits, buffers are drawn from their core::Document (O(1)
//        to share; rows are cached by line stamp). Scrolling is the view's:
//        a window follows point only when point moved, so the wheel can look
//        elsewhere, and Lisp is told the new window-start.
//
// `g_engine` is null only for the widget bench (`eemacs-gui --bench`, the
// tests, most snapshot scenes), which drives the same widgets from sample
// buffers so each one can be exercised without Lisp.

#include <eemacs/core/engine_view.hpp>

#include <eemacs/gui/widgets/frame/popup/drop_zone/drop_zone.hpp>

#include "editor/model.hpp"

namespace eemacs::app {

/// The backend the frame draws (null: the widget bench).
inline eemacs::core::EngineLink* g_engine = nullptr;

/// Is this frame drawing the engine (it has received a snapshot)?
[[nodiscard]] inline bool on_engine(const Model& m) noexcept { return m.snapshot != nullptr; }

/// A mayag key press as Emacs names it; nullopt when it's a plain printable
/// key (its character arrives as text) or a bare modifier.
[[nodiscard]] std::optional<eemacs::core::Key> emacs_key(const mayag::KeyEvent& k);

/// The Lisp that puts the engine in this profile: Beginner is
/// eemacs-zed-mode (Zed's keys, on Cmd for a Mac keyboard), Emacs is Emacs.
[[nodiscard]] std::string profile_form(const Model& m);

/// Lisp to run once at engine start, before init.el: the frame is a 24-bit
/// colour display, and eemacs's house themes are deftheme files on
/// `custom-theme-load-path' (written to the cache), so `(load-theme 'nord)'
/// in init.el works like any theme.
[[nodiscard]] std::string faces_setup_lisp();

/// Does the window, not Lisp, own the keyboard right now? While a surface
/// the frame draws and runs is up — the first-run chooser, the quit
/// prompt, an open menu, a context menu, the project panel's filter — its
/// keys go to it (and Escape closes it); F10 opens the menu bar. Everything
/// else is Lisp's.
/// A scroll key (arrows, Page Up / Down, Home, End) while a page with no
/// cursor (Settings, the start page) is selected: `act` scrolls it.
bool page_scroll_key(Model& m, const mayag::KeyEvent& k, bool act) noexcept;
[[nodiscard]] bool frame_owns_keys(const Model& m, const mayag::KeyEvent* k = nullptr) noexcept;

/// Draw this snapshot: buffers, windows, layout, echo area, minibuffer.
void apply_snapshot(Model& m, std::shared_ptr<const eemacs::core::Snapshot> s);

/// Keys drawn ahead of Lisp (ahead.cpp). A letter typed into a file goes to
/// Lisp, which runs the command, its hooks and whatever the language's mode
/// and server hang on them, and sends a frame: a few milliseconds, more when
/// it is in the middle of a server's answer. The letter does not wait for
/// that: where Lisp said such a key only puts its character in the text
/// (`Snapshot::plain_chars`), the window puts it there itself, in the frame
/// the key arrives in, and Lisp's frame of it takes its place when it comes.
/// Both send the key to Lisp, drawn ahead or not.
void type_to_lisp(Model& m, std::string_view text);
void key_to_lisp(Model& m, const mayag::KeyEvent& ev, const eemacs::core::Key& key);
/// The last step of apply_snapshot: what Lisp has not run yet, drawn again.
void replay_ahead(Model& m);
/// How long a colour that changes under the typing has to last before it is drawn.
inline constexpr std::chrono::milliseconds kColoursHold{400};

/// The echo row: the engine's message, or its minibuffer and candidates.
[[nodiscard]] EchoState engine_echo(const Model& m);
/// A beginner sees a completing minibuffer as the centred palette.
[[nodiscard]] std::optional<Palette> engine_palette(const Model& m);
/// The completion popup at point (Lisp's eemacs-popup-mode), if open.
[[nodiscard]] std::optional<CompletionPopup> engine_popup(const Model& m);
/// A beginner sees isearch / query-replace as a find bar over the window.
[[nodiscard]] std::optional<FindBar> engine_find_bar(const Model& m);

/// The frame's size in character cells, for the engine (what C-v scrolls by).
void send_frame_size(const Model& m);
/// A divider was let go (or its panes evened out): Lisp's windows take the panes' sizes.
void send_pane_sizes(Model& m, SplitId split);

/// Mouse input. Everything that is buffer state goes to Lisp: a press,
/// click or drag in text, the gutter, the mode line's buffer segments, the
/// header line's crumbs, file tabs, minibuffer candidates. The wheel scrolls
/// the view here and sets Lisp's window-start. Returns false for chrome the
/// frame owns (dividers, menus, the project panel, workspace tabs, pages).
/// Where what is being dragged would land if let go now: the pane under the
/// pointer (its rect, tabs to mode line) and the part of it (DropZone): the
/// middle, a side (a new pane there), or its tab strip, in front of tab
/// `before` (-1: after the last) at `mark_x`.
struct TabDrop {
    WindowId        to{};
    DropZone::Where where = DropZone::Where::centre;
    mayag::Rect     pane{};
    int             before = -1;
    float           mark_x = 0;
};
[[nodiscard]] std::optional<TabDrop> tab_drop(const Model& m);
/// A shell of the terminal panel ("*Terminal*", "*Terminal 2*")?
[[nodiscard]] inline bool is_terminal(std::string_view buffer) noexcept { return buffer.starts_with("*Terminal"); }
bool engine_press(Model& m, std::uint64_t node, mayag::Vec2 local, mayag::MouseButton button, mayag::Mods mods = {});
bool engine_click(Model& m, std::uint64_t node, mayag::Vec2 local, int count, mayag::MouseButton button);
bool engine_drag(Model& m, mayag::Vec2 local);
bool engine_wheel(Model& m, std::uint64_t node, mayag::Vec2 delta);
/// The picture a pane shows (the selected one's), larger, smaller, its own
/// size or whole; false when it shows none.
enum class PictureZoom : std::uint8_t { out, in, own, whole, fill };
/// What is at `at` in the pane (its middle) stays there.
bool zoom_picture(Model& m, std::optional<WindowId> pane, PictureZoom how, std::optional<mayag::Vec2> at = {});
bool drag_picture(Model& m, const mayag::Dragged& g);

/// A menu item, palette row, page button or toolbar click names a command.
/// Editing commands (files, buffers, windows, undo, the kill ring, M-x,
/// macros) run in Lisp as `call-interactively` of their symbol, so init.el's
/// remaps and advice apply; the frame's own (themes, Settings, the profile,
/// chrome toggles) stay here. True if Lisp runs it.
bool engine_command(Model& m, eemacs::core::Command c);

/// The commands this frontend runs itself: Lisp's palette asks for them.
inline constexpr eemacs::core::Command kOwnCommands[] = {
    eemacs::core::Command::load_theme,          eemacs::core::Command::next_theme,
    eemacs::core::Command::toggle_line_numbers, eemacs::core::Command::toggle_hl_line,
    eemacs::core::Command::toggle_scroll_bar,   eemacs::core::Command::toggle_tab_line,
    eemacs::core::Command::toggle_header_line,  eemacs::core::Command::toggle_indent_guides,
    eemacs::core::Command::toggle_sideline,     eemacs::core::Command::filter_tree,
    eemacs::core::Command::choose_setup,        eemacs::core::Command::describe_mouse,
    eemacs::core::Command::about,
};

} // namespace eemacs::app
