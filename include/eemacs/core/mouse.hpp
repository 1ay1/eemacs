#pragma once
// eemacs::core — what a mouse action means to Lisp, decided once.
//
// Both frontends hit-test in their own units (pixels, cells) and end up with
// "this window, this line/col, this button, this many clicks". The Lisp form
// to post for that is the same on both; it is built here.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/engine_view.hpp>

namespace eemacs::core::mouse {

/// The clickable part of a Lisp format line at byte `byte` of its text.
[[nodiscard]] const FormatLine::Click* click_at(const FormatLine& l, std::uint32_t byte) noexcept;

enum class Button { left, middle, right };
enum class Line { mode, header, tab };   // a Lisp format line

/// A Lisp string literal for v.
[[nodiscard]] std::string lisp_str(std::string_view v);

/// (FN WINDOW LINE COL [EXTRA])
[[nodiscard]] std::string at(int window, int line, int col, std::string_view fn, std::string_view extra = {});

/// A press in the text: moves point (left), yanks (middle), context menu
/// (right, when context-menu-mode) — else a plain click.
[[nodiscard]] std::string press(int window, int line, int col, Button b, bool context_menu_mode);

/// A release without a drag: count 1 follows a link; 2 selects a word, 3+ a line.
[[nodiscard]] std::string click(int window, int line, int col, int count);

/// A drag to (line, col): extends the region from the press.
[[nodiscard]] std::string drag(int window, int line, int col);

/// The window starts at line top.
[[nodiscard]] std::string scroll_to(int window, int top);

/// A click on a Lisp mode / header / tab line at charpos in its formatted text.
[[nodiscard]] std::string format_line(int window, Line l, int charpos, Button b);

/// A buffer tab (close: the × or a middle click).
[[nodiscard]] std::string tab(int window, std::string_view buffer, bool close);

/// The Lisp menu (menu bar / context menu): choose item n, or close it.
[[nodiscard]] std::string menu_choose(int n);
[[nodiscard]] std::string menu_close();

/// Keys while Lisp's menu is open belong to the menu, not Lisp (both
/// frontends: frame owns keys while Snapshot::lisp_menu is set).
enum class MenuKey { close, down, up, choose, other };
struct MenuStep {
    std::optional<int> selected;   // the keyboard selection after the key
    std::string        post;       // Lisp to post (empty: none)
};
[[nodiscard]] MenuStep lisp_menu_key(const std::vector<Snapshot::MenuItemView>& items, std::optional<int> selected,
                                     MenuKey k);
/// Open the menu-bar menu `key` (a symbol name from menu-bar-keymap).
[[nodiscard]] std::string menu_bar_open(std::string_view key);

/// A native mode-line segment (buffer, state, position, problems, major_mode,
/// minor_modes, vc, encoding).
[[nodiscard]] std::string mode_line_segment(int window, std::string_view segment);
/// A breadcrumb folder (dir: an absolute path ending in /, empty: the project).
[[nodiscard]] std::string crumb(int window, std::string_view dir);
/// The folder breadcrumb `index` of `crumbs` names, for a window on `file`:
/// the last crumb is the file's own folder, each before it one folder up.
/// Ends in /; empty when there is no such crumb.
[[nodiscard]] std::string crumb_dir(const std::string& file, std::size_t crumbs, std::size_t index);
/// A workspace tab (tab-bar): select or close tab `index` (0-based); new.
[[nodiscard]] std::string workspace(int index, bool close);
[[nodiscard]] std::string workspace_new();
/// A click on a completion candidate (`index` in the whole list) chooses it.
[[nodiscard]] std::string candidate(int index);
/// A row of the completion popup at point (corfu-style): insert it.
[[nodiscard]] std::string popup_insert(int index);
/// The line count a wheel notch scrolls.
inline constexpr int kWheelLines = 3;
/// Ctrl/⌘-click: go to the definition there. Alt-click (beginner): another cursor.
[[nodiscard]] std::string definition_at(int window, int line, int col);
[[nodiscard]] std::string cursor_add_at(int window, int line, int col);
/// Alt+Shift+drag (beginner): a box from (line, col) to (to_line, to_col), a
/// cursor on each of its lines. Columns are as drawn (a tab is several).
[[nodiscard]] std::string column_select(int window, int line, int col, int to_line, int to_col);
/// A press in the gutter (line numbers): select that whole line.
[[nodiscard]] std::string select_line(int window, int line);
/// The wheel over the completion list: the next / previous candidate.
[[nodiscard]] std::string completion_wheel(bool down);
/// A divider was dragged: one window of each pane it parts (side by side, or
/// stacked) and the columns or lines that pane has now.
[[nodiscard]] std::string pane_sizes(bool side_by_side, const std::vector<int>& windows, const std::vector<int>& cells);

} // namespace eemacs::core::mouse
