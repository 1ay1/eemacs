#pragma once
// eemacs::core — the command layer every frontend shares.
//
// No UI library here: just the commands, their two names, key notation and
// search. Every command has TWO names. Beginners see a plain title, a
// one-line summary and their keyboard's shortcut; Emacs users see the Lisp
// symbol, its docstring and `C-x` notation. Search always matches both, so
// either crowd finds anything. The TUI (maya) and the GUI (mayag) render the
// results with their own widgets.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

enum class Command : std::uint8_t {
    find_file, save_buffer, kill_buffer, switch_buffer, quit,
    undo, redo, cut, copy, paste, mark_whole_buffer,
    split_below, split_right, delete_window, delete_other_windows, other_window, balance_windows,
    load_theme, next_theme, toggle_line_numbers, toggle_hl_line, toggle_scroll_bar,
    toggle_tab_line, toggle_header_line, toggle_indent_guides, toggle_sideline,
    magit_status, complete_at_point, eldoc, record_macro, execute_command, new_tab, close_tab,
    describe_mouse, about, toggle_profile, welcome, settings, open_config, choose_setup, toggle_sidebar,
    quick_open, show_problems, next_problem, prev_problem, filter_tree, next_tab, prev_tab, close_other_tabs,
    vc_next_action, vc_diff, next_change, prev_change, revert_change, search_project,
    go_to_definition, find_references, rename_symbol, format_buffer, code_actions,
    new_file, save_as, reopen_closed, find_text, replace_text, go_to_line, go_to_symbol,
    toggle_comment, duplicate_line, toggle_terminal,
    go_back, go_forward, outline_panel, project_symbols, toggle_fold, fold_all, unfold_all,
    expand_selection, shrink_selection, join_lines,
    sort_lines, sort_lines_down, unique_lines, reverse_lines, upper_case, lower_case, title_case, trim_spaces, delete_line,
    save_all, close_others, close_all,
    zoom_in, zoom_out, zoom_reset, choose_language, reveal_file, copy_path, open_project, new_window,
    toggle_wrap, preview, replace_project, undo_project_replace, run_task, run_again, pin_tab, zoom_pane, switch_branch, all_changes, toggle_hints,
    open_folder, new_terminal, debug_start, debug_breakpoint, debug_panel, debug_stop, debug_evaluate, debug_clear, find_callers, next_conflict, previous_conflict, keep_yours, keep_theirs, keep_both, file_history,
    extensions,
    split_left, split_up, pane_left, pane_right, pane_up, pane_down, swap_left, swap_right, swap_up, swap_down,
    move_tab_left, move_tab_right, move_tab_up, move_tab_down,
    previous_edit, next_edit, open_changed_files, terminal_here, send_to_terminal, find_in_folder, web_browser, compare_files, mail,
    keyboard_shortcuts,
    connect_server, forward_port, run_test, edit_results,
    git_set_aside, git_bring_back, git_undo_commit, git_amend, debug_condition, change_shortcut, reset_shortcuts,
};

/// Where a command lives for someone who doesn't know Emacs: the palette
/// groups by it, in this order.
enum class Category : std::uint8_t { file, edit, view, window, tabs, code, git, appearance, help };
[[nodiscard]] std::string_view category_name(Category c) noexcept;

struct CommandInfo {
    Command          id;
    std::string_view name;      // Lisp symbol:   "split-window-right"
    std::string_view keys;      // Emacs binding: "C-x 3"
    std::string_view doc;       // Emacs docstring
    std::string_view title;     // "Split Right"
    std::string_view summary;   // "Show two views side by side"
    Category         category;
    std::string_view cua;       // the Mac accelerator after ⌘: "s", "S-p" (shift), "" (none)
};

[[nodiscard]] std::span<const CommandInfo> commands() noexcept;
[[nodiscard]] const CommandInfo& info(Command c) noexcept;
/// The ⌘ accelerators as Lisp: binds s-<key> to each command's symbol in
/// `global-map` where that command exists (what GNU Emacs's ns-win.el does
/// on a Mac). An engine-backed frontend evaluates it once.
[[nodiscard]] std::string cmd_keys_lisp();
/// Lisp setting `eemacs-command-titles` to ((SYMBOL TITLE . SUMMARY) ...):
/// the palette matches and ranks a beginner's commands by their plain names.
/// OWN: what the frontend itself runs (themes, the frame's chrome): each gets
/// a Lisp command that asks for it (Snapshot::frontend_command).
[[nodiscard]] std::string command_titles_lisp(std::span<const Command> own = {});
/// The symbol a beginner's palette and keys run for c (eemacs-save for save-buffer).
[[nodiscard]] std::string_view beginner_name(Command c) noexcept;
/// The Lisp a click on command c posts: the command a beginner's key runs
/// (eemacs-save for save-buffer), called interactively, when it exists.
[[nodiscard]] std::string command_lisp(Command c);

// ── who the UI is talking to ─────────────────────────────────────────────

/// Beginner: plain names, the keyboard's own notation, no Lisp on screen.
/// Emacs: symbols, `C-x` notation, *scratch* — the classic experience.
/// Same commands underneath; only the naming layer changes.
enum class Profile : std::uint8_t { beginner, emacs };

/// How keys are written: "C-x C-f" / "⌃X ⌃F" / "Ctrl+X, Ctrl+F".
enum class KeyStyle : std::uint8_t { emacs, mac, pc };

struct Naming {
    Profile  profile = Profile::beginner;
    KeyStyle style = KeyStyle::emacs;
    /// ⌘ accelerators exist (a GUI on a Mac). A terminal never sees ⌘, so it
    /// shows the Emacs binding in the keyboard's notation instead.
    bool     cmd_keys = false;
    /// The frontend runs eemacs-zed-mode for beginners: Zed's keys (Ctrl+S
    /// on a PC, ⌘S on a Mac) are the ones to show. A frontend without it
    /// shows the Emacs binding in the keyboard's notation.
    bool     zed_keys = false;

    [[nodiscard]] constexpr bool beginner() const noexcept { return profile == Profile::beginner; }
};

/// The naming for a profile: Emacs notation for Emacs users, the
/// keyboard's own (Mac glyphs or PC words) for beginners.
[[nodiscard]] Naming naming(Profile p, bool mac_keyboard, bool cmd_keys) noexcept;

/// One Emacs key in a style: "C-x" → "⌃X" / "Ctrl+X".
[[nodiscard]] std::string pretty_key(std::string_view emacs, KeyStyle s);
/// A key sequence: "C-x C-f" → "⌃X ⌃F" / "Ctrl+X, Ctrl+F".
[[nodiscard]] std::string pretty_keys(std::string_view emacs, KeyStyle s);
/// The shortcuts a user gave commands (`eemacs--shortcuts-spec': "COMMAND KEYS"
/// each, \x1f between): keys_for shows them to a beginner instead of the
/// command's own. For the thread that draws.
void set_own_keys(std::string_view spec);
/// A command's shortcut as the naming shows it ("" when it has none).
[[nodiscard]] std::string keys_for(const Naming& n, Command c);
/// A command's name as the naming shows it.
[[nodiscard]] std::string_view label_for(const Naming& n, Command c) noexcept;
/// The command ⌘<key> runs (key: 'a'..'z', '\\', ','), if accelerators exist.
[[nodiscard]] std::optional<Command> accelerator(const Naming& n, char key, bool shift) noexcept;

/// "ELisp/l" → "Emacs Lisp": a major mode as a beginner would say it.
[[nodiscard]] std::string friendly_mode(std::string_view major);
/// Does anything look for problems in a file of this (friendly) mode? Not in
/// an archive, a database or a file's bytes, which are only looked at.
[[nodiscard]] bool mode_checked(std::string_view friendly);
/// "tokyo-night" as a beginner reads it: "Tokyo Night".
[[nodiscard]] std::string friendly_theme(std::string_view name);

/// Orderless: every space-separated token must occur (case-insensitively);
/// returns the matched code-point indices (ASCII names).
[[nodiscard]] std::optional<std::vector<int>> orderless(std::string_view text, std::string_view input);

/// A palette row for a command.
struct CommandMatch {
    Command                    id;
    std::string                text;         // title or symbol
    std::string                annotation;   // summary or docstring
    std::optional<std::string> keys;
    std::optional<std::string> group;        // category heading (beginners)
    std::vector<int>           matches;      // highlighted code points of `text`
};
/// Beginners: titles grouped by category, matched on title, symbol AND
/// summary. Emacs: symbols in table order.
[[nodiscard]] std::vector<CommandMatch> search_commands(const Naming& n, std::string_view input);
/// The command a palette row's text names (title or symbol).
[[nodiscard]] std::optional<Command> command_named(std::string_view text) noexcept;

/// The `C-x` prefix map, with both names.
struct KeyBinding {
    std::string_view       key;
    std::string_view       description;   // Lisp symbol (Emacs mode)
    std::string_view       title;         // what beginners read
    bool                   prefix = false;
    std::optional<Command> command;
};
[[nodiscard]] std::span<const KeyBinding> c_x_map() noexcept;

/// Every prefix map the frontends know: "C-x", "C-x p" (project), "M-g"
/// (goto), "C-c" (user keys). Empty for an unknown prefix. The which-key
/// popup lists one; key dispatch and clicks on its entries read the same table.
[[nodiscard]] std::span<const KeyBinding> prefix_map(std::string_view prefix) noexcept;
/// The binding for `key` under `prefix`, or null.
[[nodiscard]] const KeyBinding* binding_for(std::string_view prefix, std::string_view key) noexcept;

} // namespace eemacs::core
