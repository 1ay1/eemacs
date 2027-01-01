// eemacs::core — the command table, key notation and search.

#include <eemacs/core/commands.hpp>
#include <eemacs/core/themes.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <utility>

namespace eemacs::core {

namespace {

// the Beginner command that does a table command's job anywhere: Format
// Document formats without a language server too (lisp/keys/)
constexpr std::pair<std::string_view, std::string_view> kWrappers[] = {
    {"eglot-format-buffer", "eemacs-format"}, {"eglot-rename", "eemacs-rename"},
    {"eglot-code-actions", "eemacs-quick-fix"}, {"project-find-file", "eemacs-quick-open"},
    {"save-buffer", "eemacs-save"}, {"kill-buffer", "eemacs-close"},
    {"kill-region", "eemacs-cut"}, {"kill-ring-save", "eemacs-copy"}, {"yank", "eemacs-paste"},
    {"save-buffers-kill-terminal", "eemacs-quit"}, {"mark-whole-buffer", "eemacs-select-all"},
    {"split-window-right", "eemacs-split-right"}, {"split-window-below", "eemacs-split-down"},
    {"completion-at-point", "eemacs-suggest"}, {"customize", "eemacs--settings"},
    {"switch-to-buffer", "eemacs-switch-file"}, {"magit-dispatch", "eemacs-git"},
    {"vc-diff", "eemacs-show-changes"}, {"diff-hl-next-hunk", "eemacs-next-change"},
    {"diff-hl-previous-hunk", "eemacs-previous-change"}, {"diff-hl-revert-hunk", "eemacs-revert-change"},
    {"eldoc-doc-buffer", "eemacs-show-documentation"}, {"xref-find-definitions", "eemacs-go-to-definition"},
    {"xref-find-references", "eemacs-find-references"}, {"flymake-show-buffer-diagnostics", "eemacs-problems"},
    {"flymake-goto-next-error", "eemacs-next-problem"}, {"flymake-goto-prev-error", "eemacs-previous-problem"},
    {"kmacro-start-macro", "eemacs-record-keys"}, {"delete-window", "eemacs-close-pane"},
    {"balance-windows", "eemacs-even-panes"}, {"isearch-forward", "eemacs-find"},
    {"query-replace", "eemacs-replace"}, {"comment-line", "eemacs-comment"},
    {"imenu", "eemacs-go-to-symbol"}, {"find-file", "eemacs-open-file"}, {"write-file", "eemacs-save-as"},
    // the frame's own, which the frontend runs (command_titles_lisp's OWN)
    {"load-theme", "eemacs-ui-load-theme"}, {"eemacs-next-theme", "eemacs-ui-next-theme"},
    {"display-line-numbers-mode", "eemacs-ui-line-numbers"}, {"hl-line-mode", "eemacs-ui-highlight-line"},
    {"scroll-bar-mode", "eemacs-ui-scroll-bar"}, {"tab-line-mode", "eemacs-ui-file-tabs"},
    {"breadcrumb-mode", "eemacs-ui-breadcrumbs"}, {"indent-bars-mode", "eemacs-ui-indent-guides"},
    {"flymake-sideline-mode", "eemacs-ui-inline-problems"}, {"eemacs-filter-project-panel", "eemacs-ui-filter-files"},
    {"eemacs-choose-setup", "eemacs-ui-choose-setup"}, {"describe-mouse", "eemacs-ui-mouse-guide"},
    {"about-eemacs", "eemacs-ui-about"},
};

[[nodiscard]] constexpr std::string_view wrapper_of(std::string_view table_name) noexcept {
    for (const auto& [table, wrapper] : kWrappers)
        if (table == table_name) return wrapper;
    return table_name;
}

// id, Lisp symbol, Emacs keys, docstring, | title, plain summary, category, Mac accelerator
constexpr auto kCommands = std::to_array<CommandInfo>({
    {Command::find_file, "find-file", "C-x C-f", "Edit file FILENAME",
     "Open File\u2026", "Open a file from disk", Category::file, "o"},
    {Command::save_buffer, "save-buffer", "C-x C-s", "Save current buffer in visited file",
     "Save", "Save this file", Category::file, "s"},
    {Command::kill_buffer, "kill-buffer", "C-x k", "Kill the buffer specified by BUFFER-OR-NAME",
     "Close File", "Close the file you're looking at", Category::file, "w"},
    {Command::switch_buffer, "switch-to-buffer", "C-x b", "Display buffer in the selected window",
     "Switch Open File\u2026", "Jump between the files you have open", Category::file, ""},
    {Command::quick_open, "project-find-file", "C-x p f", "Visit a file in the current project",
     "Quick Open\u2026", "Find any file in the project by typing part of its name", Category::file, "p"},
    {Command::new_file, "eemacs-new-file", "", "Make a new buffer for a file not saved yet",
     "New File", "Start an empty file; saving asks for its name", Category::file, "n"},
    {Command::save_as, "write-file", "C-x C-w", "Write current buffer into file FILENAME",
     "Save As\u2026", "Save this file under another name", Category::file, "S-s"},
    {Command::reopen_closed, "eemacs-reopen-closed", "", "Visit the file closed last",
     "Reopen Closed File", "Bring back the file you closed last", Category::file, "S-t"},
    {Command::find_text, "isearch-forward", "C-s", "Do incremental search forward",
     "Find\u2026", "Find text in this file", Category::edit, "f"},
    {Command::replace_text, "query-replace", "M-%", "Replace some occurrences of FROM-STRING with TO-STRING",
     "Replace\u2026", "Change text in this file, one match at a time or all at once", Category::edit, "h"},
    {Command::toggle_comment, "comment-line", "C-x C-;", "Comment or uncomment current line",
     "Toggle Comment", "Turn the selected lines into comments, or back", Category::edit, "/"},
    {Command::duplicate_line, "eemacs-duplicate-line-down", "", "Duplicate the current line",
     "Duplicate Line", "Copy this line below itself", Category::edit, "S-d"},
    {Command::go_to_line, "goto-line", "M-g g", "Go to LINE, counting from line 1",
     "Go to Line\u2026", "Jump to a line by its number", Category::code, "g"},
    {Command::go_to_symbol, "imenu", "M-g i", "Jump to a place in the buffer chosen using a buffer menu",
     "Go to Symbol\u2026", "Jump to a function or class in this file", Category::code, "S-o"},
    {Command::toggle_terminal, "eemacs-terminal", "", "Show or hide the terminal",
     "Terminal", "Show or hide a terminal at the bottom", Category::view, "`"},
    {Command::open_project, "eemacs-open-project", "", "Open a project you worked on before, or any folder",
     "Open Recent Project\u2026", "Open a folder you worked in before", Category::file, ""},
    {Command::new_window, "eemacs-new-window", "", "Open another eemacs window",
     "New Window", "Open another eemacs window", Category::file, ""},
    {Command::save_all, "eemacs-save-all", "", "Save every file with changes",
     "Save All", "Save every file with changes", Category::file, ""},
    {Command::close_others, "eemacs-close-others", "", "Close every file but this one",
     "Close Other Files", "Close every file but this one", Category::file, ""},
    {Command::close_all, "eemacs-close-all", "", "Close every file",
     "Close All Files", "Close every file", Category::file, ""},
    {Command::copy_path, "eemacs-copy-path", "", "Copy where this file is",
     "Copy Path", "Copy where this file is", Category::file, ""},
    {Command::reveal_file, "eemacs-reveal-file", "", "Show this file in the system's file manager",
     "Show in File Manager", "Show this file in the system's file manager", Category::file, ""},
    {Command::expand_selection, "eemacs-expand-selection", "", "Select the word, argument, statement or block around the selection",
     "Expand Selection", "Select the word, argument, statement or block around the selection", Category::edit, ""},
    {Command::shrink_selection, "eemacs-shrink-selection", "", "Undo Expand Selection, a step at a time",
     "Shrink Selection", "Undo Expand Selection, a step at a time", Category::edit, ""},
    {Command::join_lines, "eemacs-join-lines", "", "Join the next line to this one",
     "Join Lines", "Join the next line to this one", Category::edit, ""},
    {Command::sort_lines, "eemacs-sort-lines", "", "Sort the selected lines (or the file) from A to Z",
     "Sort Lines", "Sort the selected lines, or the whole file, from A to Z", Category::edit, ""},
    {Command::sort_lines_down, "eemacs-sort-lines-down", "", "Sort the selected lines (or the file) from Z to A",
     "Sort Lines Z to A", "Sort the selected lines, or the whole file, from Z to A", Category::edit, ""},
    {Command::unique_lines, "eemacs-unique-lines", "", "Remove lines that repeat an earlier one",
     "Remove Duplicate Lines", "Remove the lines that repeat an earlier one", Category::edit, ""},
    {Command::reverse_lines, "eemacs-reverse-lines", "", "Put the selected lines (or the file) in the opposite order",
     "Reverse Lines", "Put the selected lines, or the whole file, in the opposite order", Category::edit, ""},
    {Command::upper_case, "eemacs-upper-case", "", "Make the selection (or the word) capitals",
     "Uppercase", "Make the selection, or the word at the cursor, capitals", Category::edit, ""},
    {Command::lower_case, "eemacs-lower-case", "", "Make the selection (or the word) small letters",
     "Lowercase", "Make the selection, or the word at the cursor, small letters", Category::edit, ""},
    {Command::title_case, "eemacs-title-case", "", "Begin each word of the selection (or the word) with a capital",
     "Title Case", "Begin each word of the selection with a capital", Category::edit, ""},
    {Command::trim_spaces, "eemacs-trim-spaces", "", "Remove the spaces at the ends of lines",
     "Trim Trailing Spaces", "Remove the spaces at the ends of the selected lines, or of every line", Category::edit, ""},
    {Command::delete_line, "eemacs-delete-line", "", "Delete the line the cursor is on",
     "Delete Line", "Delete the line the cursor is on, or the selected lines", Category::edit, ""},
    {Command::toggle_fold, "eemacs-toggle-fold", "", "Fold the block at the cursor, or open it",
     "Toggle Fold", "Fold the block at the cursor, or open it", Category::edit, ""},
    {Command::fold_all, "eemacs-fold-all", "", "Fold every outermost block",
     "Fold All", "Fold every outermost block", Category::edit, ""},
    {Command::unfold_all, "eemacs-unfold-all", "", "Open every fold",
     "Unfold All", "Open every fold", Category::edit, ""},
    {Command::outline_panel, "eemacs-outline-panel", "", "Show this file's functions and classes at the left",
     "Outline Panel", "Show this file's functions and classes at the left", Category::view, ""},
    {Command::zoom_in, "eemacs-zoom-in", "", "Make the text larger",
     "Zoom In", "Make the text larger", Category::view, ""},
    {Command::zoom_out, "eemacs-zoom-out", "", "Make the text smaller",
     "Zoom Out", "Make the text smaller", Category::view, ""},
    {Command::zoom_reset, "eemacs-zoom-reset", "", "Text at its usual size",
     "Reset Zoom", "Text at its usual size", Category::view, ""},
    {Command::go_back, "eemacs-go-back", "", "Go back to where you were before",
     "Go Back", "Go back to where you were before", Category::code, ""},
    {Command::go_forward, "eemacs-go-forward", "", "Undo Go Back",
     "Go Forward", "Undo Go Back", Category::code, ""},
    {Command::project_symbols, "eemacs-project-symbols", "", "Jump to a function or class anywhere in the project",
     "Go to Symbol in Project\u2026", "Jump to a function or class anywhere in the project", Category::code, ""},
    {Command::choose_language, "eemacs-choose-language", "", "Choose the language this file is read as",
     "Change Language\u2026", "Choose the language this file is read as", Category::code, ""},
    {Command::toggle_wrap, "eemacs-toggle-wrap", "", "Continue this file's long lines on the next row, or stop",
     "Wrap Long Lines", "Continue this file's long lines on the next row, or stop", Category::view, ""},
    {Command::preview, "eemacs-preview", "", "Show this file as what it is: a document, a table, a page, a picture",
     "Preview", "Show this file as what it is: a document, a table, a page, a picture", Category::view, ""},
    {Command::zoom_pane, "eemacs-zoom-pane", "", "Let this pane fill the window; again, bring the others back",
     "Zoom Pane", "Let this pane fill the window; again, bring the others back", Category::window, ""},
    {Command::replace_project, "eemacs-replace-in-project", "", "Replace some text in every file of the project",
     "Replace in Project\u2026", "Replace some text in every file of the project", Category::edit, ""},
    {Command::undo_project_replace, "eemacs-undo-project-replace", "", "Take back the last Replace in Project",
     "Undo Project Replace", "Take back the last Replace in Project", Category::edit, ""},
    {Command::run_task, "eemacs-run-task", "", "Run one of the project's tasks, or any command, in the terminal",
     "Run Task\u2026", "Run one of the project's tasks, or any command, in the terminal", Category::code, ""},
    {Command::run_test, "eemacs-run-test", "", "Run the test the cursor is in, that one alone",
     "Run Test at Cursor", "Run the one test the cursor is in, in the terminal", Category::code, ""},
    {Command::edit_results, "eemacs-edit-results", "", "Every line Find in Project found, in one buffer to edit",
     "Edit Results Together", "Change every place Find in Project found, in one page", Category::edit, ""},
    {Command::run_again, "eemacs-run-again", "", "Run the last task again",
     "Run Last Task Again", "Run the last task again", Category::code, ""},
    {Command::pin_tab, "eemacs-pin-tab", "", "Keep this file's tab before the others, or let it go",
     "Pin Tab", "Keep this file's tab before the others, or let it go", Category::file, ""},
    {Command::switch_branch, "eemacs-switch-branch", "", "Switch to another git branch",
     "Switch Branch\u2026", "Switch to another git branch", Category::git, ""},
    {Command::all_changes, "eemacs-all-changes", "", "Show every file's changes since the last commit",
     "Show All Changes", "Every file's changes since the last commit, in one view", Category::git, ""},
    {Command::toggle_hints, "eemacs-toggle-hints", "", "Show inlay hints, or stop",
     "Inline Hints", "Show names and types between the words of the code, or stop", Category::view, ""},
    {Command::debug_start, "eemacs-debug-start", "", "Run a program a step at a time, stopping at breakpoints",
     "Start Debugging\u2026", "Run a program a step at a time, stopping at breakpoints", Category::code, ""},
    {Command::debug_breakpoint, "eemacs-debug-breakpoint", "", "Stop at this line when debugging, or don't any more",
     "Toggle Breakpoint", "Stop at this line when debugging, or don't any more", Category::code, ""},
    {Command::debug_panel, "eemacs-debug-panel", "", "Show the variables, the call stack and the breakpoints at the left",
     "Debugger Panel", "Show the variables, the call stack and the breakpoints at the left", Category::view, ""},
    {Command::debug_stop, "eemacs-debug-stop", "", "Stop the debugger, and the program with it",
     "Stop Debugging", "Stop the debugger, and the program with it", Category::code, ""},
    {Command::debug_evaluate, "eemacs-debug-evaluate", "", "Work out an expression where the program is stopped",
     "Evaluate\u2026", "Work out an expression where the program is stopped", Category::code, ""},
    {Command::debug_clear, "eemacs-debug-clear", "", "Remove every breakpoint",
     "Remove All Breakpoints", "Remove every breakpoint", Category::code, ""},
    {Command::debug_condition, "eemacs-debug-condition", "", "Stop at this line only when an expression is true",
     "Conditional Breakpoint\u2026", "Stop at this line only when an expression is true", Category::code, ""},
    {Command::git_set_aside, "eemacs-git-set-aside", "", "Put the changes since the last commit away (git stash)",
     "Set Changes Aside\u2026", "Put every change since the last commit away, to bring back later (git stash)", Category::git, ""},
    {Command::git_bring_back, "eemacs-git-bring-back", "", "Put changes that were set aside back (git stash pop)",
     "Bring Changes Back\u2026", "Put changes that were set aside back into the files (git stash pop)", Category::git, ""},
    {Command::git_undo_commit, "eemacs-git-undo-commit", "", "Take back the last commit; its changes stay",
     "Undo Last Commit", "Take back the last commit; its changes stay in the files", Category::git, ""},
    {Command::git_amend, "eemacs-git-amend", "", "Add what is staged to the last commit, with another message",
     "Change Last Commit\u2026", "Add what is ticked to the last commit, or give it another message (git amend)", Category::git, ""},
    {Command::find_callers, "eemacs-find-callers", "", "List what calls the function at the cursor",
     "Find Callers", "List what calls the function at the cursor", Category::code, ""},
    {Command::file_history, "eemacs-file-history", "", "Show what a past commit did to this file",
     "File History\u2026", "This file's commits, and what each changed in it", Category::git, ""},
    {Command::next_conflict, "eemacs-next-conflict", "", "Go to the next merge conflict in the buffer",
     "Next Merge Conflict", "Go to the next place where two changes clash", Category::git, ""},
    {Command::previous_conflict, "eemacs-previous-conflict", "", "Go to the previous merge conflict in the buffer",
     "Previous Merge Conflict", "Go to the place before where two changes clash", Category::git, ""},
    {Command::keep_yours, "eemacs-keep-yours", "", "Settle the merge conflict at point with your side",
     "Keep Yours", "Settle the merge conflict at the cursor with your side", Category::git, ""},
    {Command::keep_theirs, "eemacs-keep-theirs", "", "Settle the merge conflict at point with the other side",
     "Keep Theirs", "Settle the merge conflict at the cursor with their side", Category::git, ""},
    {Command::keep_both, "eemacs-keep-both", "", "Settle the merge conflict at point with both sides",
     "Keep Both", "Settle the merge conflict at the cursor with both sides, yours first", Category::git, ""},
    {Command::connect_server, "eemacs-remote-open", "", "Work on another computer over ssh",
     "Connect to a Server\u2026", "Open a folder of another computer, over SSH", Category::file, ""},
    {Command::forward_port, "eemacs-remote-forward-port", "", "Reach a port of this project's server from here",
     "Forward a Port\u2026", "Open what runs on this project's server in the browser here", Category::file, ""},
    {Command::open_folder, "eemacs-open-folder", "", "Open a folder as the project",
     "Open Folder\u2026", "Work in another folder: its files at the left", Category::file, ""},
    {Command::new_terminal, "eemacs-terminal-new", "", "Open one more terminal",
     "New Terminal", "Open one more terminal in the panel at the bottom", Category::view, ""},
    {Command::compare_files, "eemacs-compare-files", "", "Compare this file with another, side by side",
     "Compare With\u2026", "See what differs between this file and another", Category::file, ""},
    {Command::mail, "eemacs-mail", "", "Read mail and newsgroups",
     "Mail and News", "Read your mail and newsgroups (the first time, set them up)", Category::view, ""},
    {Command::web_browser, "eemacs-browser", "", "Open a web page in a tab, or search the web",
     "Web Browser\u2026", "Open a web page in a tab, or search the web", Category::view, ""},
    {Command::terminal_here, "eemacs-terminal-here", "", "Open a terminal in this file's folder",
     "Open Terminal Here", "Open a terminal in this file's folder", Category::view, ""},
    {Command::send_to_terminal, "eemacs-send-to-terminal", "", "Name this file, or the lines selected, in the terminal",
     "Send to Terminal", "Name this file, or the lines selected, in the terminal: for an agent there", Category::edit, ""},
    {Command::find_in_folder, "eemacs-find-in-folder", "", "Search the files in this file's folder",
     "Find in This Folder\u2026", "Search the text of the files in this file's folder", Category::edit, ""},
    {Command::search_project, "eemacs-search-project", "M-s p", "Search every file in the project as you type",
     "Find in Project\u2026", "Search the text of every file; Enter jumps to the match", Category::file, "S-f"},
    {Command::quit, "save-buffers-kill-terminal", "C-x C-c", "Offer to save each buffer, then kill eemacs",
     "Quit eemacs", "Close eemacs (you'll be asked about unsaved files)", Category::file, "q"},
    {Command::undo, "undo", "C-/", "Undo some previous changes",
     "Undo", "Take back the last change", Category::edit, "z"},
    {Command::redo, "undo-redo", "C-?", "Undo the last undo",
     "Redo", "Put back what you undid", Category::edit, "S-z"},
    {Command::cut, "kill-region", "C-w", "Kill the text between point and mark",
     "Cut", "Remove the selection and copy it", Category::edit, "x"},
    {Command::copy, "kill-ring-save", "M-w", "Save the region as if killed",
     "Copy", "Copy the selection", Category::edit, "c"},
    {Command::paste, "yank", "C-y", "Reinsert the most recently killed text",
     "Paste", "Insert what you copied", Category::edit, "v"},
    {Command::mark_whole_buffer, "mark-whole-buffer", "C-x h", "Put point at beginning and mark at end",
     "Select All", "Select everything in this file", Category::edit, "a"},
    {Command::split_below, "split-window-below", "C-x 2", "Split the selected window, one above the other",
     "Split Down", "Show a second view below this one", Category::window, ""},
    {Command::split_right, "split-window-right", "C-x 3", "Split the selected window side by side",
     "Split Right", "Show two views side by side", Category::window, "\\"},
    {Command::delete_window, "delete-window", "C-x 0", "Delete the selected window",
     "Close Pane", "Close this view (the file stays open)", Category::window, ""},
    {Command::delete_other_windows, "delete-other-windows", "C-x 1", "Make the selected window fill its frame",
     "Close Other Panes", "Keep only this view", Category::window, ""},
    {Command::other_window, "other-window", "C-x o", "Select another window in cyclic ordering",
     "Next Pane", "Move to the next view", Category::window, ""},
    {Command::split_left, "eemacs-split-left", "", "Split the selected window, the new one on the left",
     "Split Left", "Show a second view to the left of this one", Category::window, ""},
    {Command::split_up, "eemacs-split-up", "", "Split the selected window, the new one above",
     "Split Up", "Show a second view above this one", Category::window, ""},
    {Command::pane_left, "eemacs-pane-left", "", "Select the window to the left",
     "Go to Pane on the Left", "Move the cursor to the view on the left", Category::window, ""},
    {Command::pane_right, "eemacs-pane-right", "", "Select the window to the right",
     "Go to Pane on the Right", "Move the cursor to the view on the right", Category::window, ""},
    {Command::pane_up, "eemacs-pane-up", "", "Select the window above",
     "Go to Pane Above", "Move the cursor to the view above", Category::window, ""},
    {Command::pane_down, "eemacs-pane-down", "", "Select the window below",
     "Go to Pane Below", "Move the cursor to the view below", Category::window, ""},
    {Command::swap_left, "eemacs-swap-pane-left", "", "Swap this window with the one on the left",
     "Move Pane Left", "Trade places with the view on the left", Category::window, ""},
    {Command::swap_right, "eemacs-swap-pane-right", "", "Swap this window with the one on the right",
     "Move Pane Right", "Trade places with the view on the right", Category::window, ""},
    {Command::swap_up, "eemacs-swap-pane-up", "", "Swap this window with the one above",
     "Move Pane Up", "Trade places with the view above", Category::window, ""},
    {Command::swap_down, "eemacs-swap-pane-down", "", "Swap this window with the one below",
     "Move Pane Down", "Trade places with the view below", Category::window, ""},
    {Command::move_tab_left, "eemacs-move-tab-to-pane-left", "", "Move this tab to the window on the left (a new one if there is none)",
     "Move Tab to Pane on the Left", "This file goes to the view on the left; a new one, if there is none", Category::window, ""},
    {Command::move_tab_right, "eemacs-move-tab-to-pane-right", "", "Move this tab to the window on the right (a new one if there is none)",
     "Move Tab to Pane on the Right", "This file goes to the view on the right; a new one, if there is none", Category::window, ""},
    {Command::move_tab_up, "eemacs-move-tab-to-pane-above", "", "Move this tab to the window above (a new one if there is none)",
     "Move Tab to Pane Above", "This file goes to the view above; a new one, if there is none", Category::window, ""},
    {Command::move_tab_down, "eemacs-move-tab-to-pane-below", "", "Move this tab to the window below (a new one if there is none)",
     "Move Tab to Pane Below", "This file goes to the view below; a new one, if there is none", Category::window, ""},
    {Command::previous_edit, "eemacs-previous-edit", "", "Go to the previous place this file was changed",
     "Go to Previous Edit", "Back to where you last changed this file", Category::edit, ""},
    {Command::next_edit, "eemacs-next-edit", "", "Go to the next place this file was changed",
     "Go to Next Edit", "Forward again through the places you changed", Category::edit, ""},
    {Command::open_changed_files, "eemacs-open-changed-files", "", "Visit every file changed since the last commit",
     "Open Changed Files", "Open every file changed since the last commit", Category::git, ""},
    {Command::balance_windows, "balance-windows", "C-x +", "Make windows the same size",
     "Even Out Panes", "Make every view the same size", Category::window, ""},
    {Command::load_theme, "load-theme", "", "Load a custom theme",
     "Choose Theme\u2026", "Change colours: dark, light, high contrast", Category::appearance, ""},
    {Command::next_theme, "eemacs-next-theme", "C-c t", "Cycle to the next registered theme",
     "Next Theme", "Try the next colour theme", Category::appearance, ""},
    {Command::toggle_line_numbers, "display-line-numbers-mode", "", "Cycle line numbers: relative, absolute, off",
     "Line Numbers", "Relative, absolute, or off", Category::view, ""},
    {Command::toggle_hl_line, "hl-line-mode", "", "Highlight the current line",
     "Highlight Current Line", "Shade the line the cursor is on", Category::view, ""},
    {Command::toggle_scroll_bar, "scroll-bar-mode", "", "Toggle the overview scroll bar",
     "Scroll Bar", "Show the overview scroll bar", Category::view, ""},
    {Command::toggle_tab_line, "tab-line-mode", "", "Toggle the per-window tab line",
     "File Tabs", "Show open files as tabs above each view", Category::view, ""},
    {Command::toggle_header_line, "breadcrumb-mode", "", "Toggle the breadcrumb header line",
     "Breadcrumbs", "Show where you are: folder \u203A file \u203A function", Category::view, ""},
    {Command::toggle_sidebar, "eemacs-toggle-panel", "", "Toggle the project file tree",
     "Project Panel", "Show or hide your project's files on the left", Category::view, "b"},
    {Command::toggle_indent_guides, "indent-bars-mode", "", "Toggle indentation guides",
     "Indent Guides", "Draw lines that show nesting", Category::view, ""},
    {Command::toggle_sideline, "flymake-sideline-mode", "", "Show diagnostics at the end of their line",
     "Inline Problems", "Show errors and warnings next to the code", Category::view, ""},
    {Command::magit_status, "magit-dispatch", "C-x g", "Invoke a Magit command from a list",
     "Git\u2026", "Commit, push, pull, branch", Category::git, "S-g"},
    {Command::vc_next_action, "vc-next-action", "C-x v v", "Do the next logical version control operation",
     "Commit\u2026", "Commit the changes in this file", Category::git, ""},
    {Command::vc_diff, "vc-diff", "C-x v =", "Display diffs between file revisions",
     "Show Changes", "What changed in this file since the last commit", Category::git, ""},
    {Command::next_change, "diff-hl-next-hunk", "C-x v ]", "Go to the beginning of the next hunk",
     "Next Change", "Jump to the next changed lines", Category::git, ""},
    {Command::prev_change, "diff-hl-previous-hunk", "C-x v [", "Go to the beginning of the previous hunk",
     "Previous Change", "Jump to the previous changed lines", Category::git, ""},
    {Command::revert_change, "diff-hl-revert-hunk", "C-x v n", "Revert the diff hunk with changes at or above point",
     "Undo This Change", "Put the changed lines here back as they were in the last commit", Category::git, ""},
    {Command::complete_at_point, "completion-at-point", "M-/", "Complete the symbol at point (corfu)",
     "Suggest Completions", "Finish the word you're typing", Category::code, ""},
    {Command::eldoc, "eldoc-doc-buffer", "", "Display the documentation for the thing at point",
     "Show Documentation", "Explain the thing under the cursor", Category::code, "i"},
    {Command::go_to_definition, "xref-find-definitions", "M-.", "Find the definition of the identifier at point",
     "Go to Definition", "Jump to where the thing under the cursor is defined (F12, or Ctrl-click)", Category::code, ""},
    {Command::find_references, "xref-find-references", "M-?", "Find references to the identifier at point",
     "Find All References", "List every place the thing under the cursor is used (Shift+F12)", Category::code, ""},
    {Command::rename_symbol, "eglot-rename", "", "Rename the current symbol to NEWNAME",
     "Rename Symbol\u2026", "Rename it everywhere it's used (F2)", Category::code, ""},
    {Command::format_buffer, "eglot-format-buffer", "", "Format contents of current buffer",
     "Format Document", "Tidy the whole file the way the language's formatter does", Category::code, "S-i"},
    {Command::code_actions, "eglot-code-actions", "", "Find LSP code actions of type ACTION-KIND",
     "Quick Fix\u2026", "Fixes and refactorings the language offers here", Category::code, "."},
    {Command::show_problems, "flymake-show-buffer-diagnostics", "C-c !", "Show a list of Flymake diagnostics for the current buffer",
     "Problems\u2026", "See every error and warning, and jump to one", Category::code, "S-m"},
    {Command::next_problem, "flymake-goto-next-error", "M-g n", "Go to Nth next flymake diagnostic",
     "Next Problem", "Jump to the next error or warning", Category::code, ""},
    {Command::prev_problem, "flymake-goto-prev-error", "M-g p", "Go to Nth previous flymake diagnostic",
     "Previous Problem", "Jump to the previous error or warning", Category::code, ""},
    {Command::filter_tree, "eemacs-filter-project-panel", "C-x p /", "Filter the project panel by file name",
     "Filter Files\u2026", "Type part of a name to narrow the project panel", Category::file, ""},
    {Command::record_macro, "kmacro-start-macro", "C-x (", "Record subsequent keyboard input",
     "Record Keystrokes", "Record keys now, replay them later", Category::edit, ""},
    {Command::execute_command, "execute-extended-command", "M-x", "Read a command name, then call it",
     "Command Palette\u2026", "Search for any command by name", Category::help, "S-p"},
    {Command::new_tab, "tab-new", "C-x t 2", "Create a new tab",
     "New Workspace", "A second arrangement of panes and files, in a tab of its own", Category::tabs, ""},
    {Command::close_tab, "tab-close", "C-x t 0", "Close the current tab",
     "Close Workspace", "Close this workspace tab", Category::tabs, ""},
    {Command::next_tab, "tab-next", "C-x t o", "Switch to the next tab",
     "Next Workspace", "Go to the workspace tab on the right", Category::tabs, ""},
    {Command::prev_tab, "tab-previous", "C-x t O", "Switch to the previous tab",
     "Previous Workspace", "Go to the workspace tab on the left", Category::tabs, ""},
    {Command::close_other_tabs, "tab-close-other", "C-x t 1", "Close all other tabs",
     "Close Other Workspaces", "Keep only this workspace tab", Category::tabs, ""},
    {Command::toggle_profile, "eemacs-toggle-emacs-mode", "", "Toggle Lisp names and Emacs key notation",
     "Emacs Mode", "Show Lisp command names and Emacs key notation", Category::help, ""},
    {Command::welcome, "eemacs-welcome", "", "Show the welcome page",
     "Welcome Page", "Shortcuts and tips to get started", Category::help, ""},
    {Command::settings, "customize", "", "Customize eemacs: themes, display, keys",
     "Settings\u2026", "The editor's options: how it looks and behaves", Category::appearance, ","},
    {Command::extensions, "eemacs-extensions", "", "Browse, install and switch on packages",
     "Extensions", "Add languages, themes and tools: install with a click", Category::appearance, "S-x"},
    {Command::open_config, "eemacs-open-init-file", "", "Visit your init file",
     "Edit Settings File", "Open init.el, where every setting is a line of text", Category::appearance, ""},
    {Command::choose_setup, "eemacs-choose-setup", "", "Choose between the beginner and Emacs setups",
     "Choose Your Setup\u2026", "New to Emacs, or know it already? Pick how eemacs talks to you", Category::help, ""},
    {Command::describe_mouse, "describe-mouse", "", "What the mouse can do here",
     "Mouse Guide", "Everything you can click, drag and scroll", Category::help, ""},
    {Command::keyboard_shortcuts, "eemacs-keyboard-shortcuts", "", "List the keys and what each runs",
     "Keyboard Shortcuts", "Every shortcut, by what it is for", Category::help, ""},
    {Command::change_shortcut, "eemacs-change-shortcut", "", "Choose a command and press the keys that are to run it",
     "Change Keyboard Shortcut\u2026", "Choose a command and press the keys that are to run it", Category::help, ""},
    {Command::reset_shortcuts, "eemacs-reset-shortcuts", "", "Give every command the keys it came with",
     "Reset Keyboard Shortcuts\u2026", "Give every command the keys it came with", Category::help, ""},
    {Command::about, "about-eemacs", "", "Display information about eemacs",
     "About eemacs", "Version and credits", Category::help, ""},
});

} // namespace

std::span<const CommandInfo> commands() noexcept { return kCommands; }

const CommandInfo& info(Command c) noexcept {
    for (const auto& ci : kCommands)
        if (ci.id == c) return ci;
    return kCommands.front();
}

std::string_view category_name(Category c) noexcept {
    switch (c) {
    case Category::file:       return "FILE";
    case Category::edit:       return "EDIT";
    case Category::view:       return "VIEW";
    case Category::window:     return "PANES";
    case Category::tabs:       return "TABS";
    case Category::code:       return "CODE";
    case Category::git:        return "GIT";
    case Category::appearance: return "APPEARANCE";
    case Category::help:       return "HELP";
    }
    return "";
}

Naming naming(Profile p, bool mac_keyboard, bool cmd_keys) noexcept {
    if (p == Profile::emacs) return {p, KeyStyle::emacs, false};
    return {p, mac_keyboard ? KeyStyle::mac : KeyStyle::pc, cmd_keys && mac_keyboard};
}

std::string pretty_key(std::string_view k, KeyStyle s) {
    if (s == KeyStyle::emacs) return std::string(k);
    const bool mac = s == KeyStyle::mac;
    std::string mods, base;
    bool shift = false;
    while (k.size() > 2 && k[1] == '-') {
        switch (k[0]) {
        case 'C': mods += mac ? "\u2303" : "Ctrl+"; break;
        case 'M': mods += mac ? "\u2325" : "Alt+";  break;
        case 's': mods += mac ? "\u2318" : "Win+";  break;
        case 'S': shift = true; break;
        default: break;
        }
        k.remove_prefix(2);
    }
    if (shift) mods = mac ? "\u21E7" + mods : mods + "Shift+";   // ⇧⌘P on a Mac, Ctrl+Shift+P on a PC
    if (k.size() > 2 && k.front() == '<' && k.back() == '>') {   // <f10>, <return>, <prior>
        k = k.substr(1, k.size() - 2);
        static constexpr std::pair<std::string_view, std::string_view> names[] = {
            {"return", "Enter"}, {"prior", "Page Up"}, {"next", "Page Down"}, {"backspace", "Backspace"},
            {"delete", "Delete"}, {"escape", "Esc"}, {"tab", "Tab"}, {"home", "Home"}, {"end", "End"},
            {"up", "\u2191"}, {"down", "\u2193"}, {"left", "\u2190"}, {"right", "\u2192"}, {"insert", "Insert"}};
        for (const auto& [e, p] : names)
            if (k == e) return mods + std::string(p);
        std::string up(k);   // f10 → F10
        if (!up.empty() && up[0] >= 'a' && up[0] <= 'z') up[0] = static_cast<char>(up[0] - 32);
        return mods + up;
    }
    if (k == "RET") base = mac ? "\u21A9" : "Enter";
    else if (k == "SPC") base = "Space";
    else if (k == "TAB") base = mac ? "\u21E5" : "Tab";
    // A letter after a modifier reads like the keycap (⌃X, Ctrl+X); a bare
    // letter stays lowercase, or "O" would read as Shift+O.
    else if (k.size() == 1 && k[0] >= 'a' && k[0] <= 'z' && (!mods.empty() || shift))
        base = std::string(1, static_cast<char>(k[0] - 'a' + 'A'));
    else base = std::string(k);
    return mods + base;
}

std::string pretty_keys(std::string_view emacs, KeyStyle s) {
    if (s == KeyStyle::emacs) return std::string(emacs);
    std::string out;
    std::size_t i = 0;
    while (i < emacs.size()) {
        std::size_t j = emacs.find(' ', i);
        if (j == std::string_view::npos) j = emacs.size();
        if (!out.empty()) out += s == KeyStyle::mac ? " " : ", ";
        out += pretty_key(emacs.substr(i, j - i), s);
        i = j + 1;
    }
    return out;
}

namespace {
std::vector<std::pair<std::string, std::string>> g_own_keys;   // a command's Lisp name, its keys
}

void set_own_keys(std::string_view spec) {
    g_own_keys.clear();
    while (!spec.empty()) {
        const auto end = std::min(spec.find('\x1f'), spec.size());
        const auto one = spec.substr(0, end);
        if (const auto sp = one.find(' '); sp != one.npos) g_own_keys.emplace_back(one.substr(0, sp), one.substr(sp + 1));
        spec.remove_prefix(std::min(end + 1, spec.size()));
    }
}

std::string keys_for(const Naming& n, Command c) {
    const CommandInfo& ci = info(c);
    if (n.beginner() && n.zed_keys)
        for (const auto& [name, keys] : g_own_keys)
            if (name == ci.name || name == wrapper_of(ci.name)) return pretty_keys(keys, n.style);
    // Beginners in a frontend with Zed's keys (eemacs-zed-mode) see them: on
    // ⌘ for a Mac keyboard, on Ctrl for a PC. ⌘ alone never collides with
    // Emacs, so a Mac shows it even without the mode. Otherwise: Emacs's binding.
    if (!n.beginner() || (!n.zed_keys && !n.cmd_keys)) return pretty_keys(ci.keys, n.style);
    if (n.zed_keys) {   // the function keys every other editor has for these (lisp/keys/)
        static constexpr std::pair<Command, std::string_view> kFn[] = {
            {Command::go_to_definition, "<f12>"}, {Command::find_references, "S-<f12>"}, {Command::rename_symbol, "<f2>"},
            {Command::open_folder, "C-k C-o"},    {Command::open_project, "C-r"},
            {Command::keyboard_shortcuts, "C-k C-s"},
            {Command::debug_start, "<f4>"},       {Command::debug_breakpoint, "<f9>"},
            {Command::next_problem, "<f8>"},      {Command::prev_problem, "S-<f8>"},
            {Command::split_below, "C-k <down>"}, {Command::split_left, "C-k <left>"},   {Command::split_up, "C-k <up>"},
            {Command::pane_left, "C-k C-<left>"}, {Command::pane_right, "C-k C-<right>"},
            {Command::pane_up, "C-k C-<up>"},     {Command::pane_down, "C-k C-<down>"},
            {Command::swap_left, "C-k S-<left>"}, {Command::swap_right, "C-k S-<right>"},
            {Command::swap_up, "C-k S-<up>"},     {Command::swap_down, "C-k S-<down>"},
            {Command::move_tab_left, "C-k M-<left>"}, {Command::move_tab_right, "C-k M-<right>"},
            {Command::move_tab_up, "C-k M-<up>"},     {Command::move_tab_down, "C-k M-<down>"},
            {Command::other_window, "<f6>"},      {Command::zoom_pane, "S-<escape>"},
            {Command::previous_edit, "C-S-<backspace>"}, {Command::next_edit, "C-M-S-<backspace>"},
            {Command::zoom_in, "C-="},          {Command::zoom_out, "C--"},            {Command::zoom_reset, "C-0"},
            {Command::go_back, "M-<left>"},     {Command::go_forward, "M-<right>"},
            {Command::expand_selection, "M-S-<right>"}, {Command::shrink_selection, "M-S-<left>"},
            {Command::join_lines, "C-S-j"},     {Command::delete_line, "C-S-k"},       {Command::toggle_wrap, "M-z"},
            {Command::outline_panel, "C-S-b"},  {Command::project_symbols, "C-t"},
            {Command::run_task, "M-S-t"},       {Command::run_again, "M-t"},           {Command::new_window, "C-S-n"},
            {Command::save_all, "C-M-s"},       {Command::close_others, "C-M-t"},
        };
        for (const auto& [cmd, key] : kFn)
            if (cmd == c) return pretty_keys(key, n.style);
    }
    if (ci.cua.empty())   // Ctrl+X cuts there: an Emacs C-x sequence would be a lie
        return ci.keys.starts_with("C-x") || ci.keys.starts_with("C-c") ? std::string() : pretty_keys(ci.keys, n.style);
    std::string_view k = ci.cua;
    if (!n.cmd_keys && k == "i") return pretty_keys(ci.keys, n.style);   // Ctrl+I is Tab: only ⌘I exists
    const bool shift = k.starts_with("S-");
    if (shift) k.remove_prefix(2);
    const std::string mod = n.cmd_keys ? "s-" : "C-";
    return pretty_key(mod + (shift ? "S-" : "") + std::string(k), n.style);
}

std::string_view label_for(const Naming& n, Command c) noexcept {
    return n.beginner() ? info(c).title : info(c).name;
}

std::string cmd_keys_lisp() {
    std::string out = "(dolist (b '(";
    for (const auto& ci : commands()) {
        if (ci.cua.empty() || ci.name.empty()) continue;
        std::string key;
        for (const char c : ci.cua) {
            if (c == '\\' || c == '"') key += '\\';
            key += c;
        }
        out += "(\"s-" + key + "\" . " + std::string(ci.name) + ")";
    }
    out += ")) (when (fboundp (cdr b)) (global-set-key (kbd (car b)) (cdr b))))";
    return out;
}

std::string command_titles_lisp(std::span<const Command> own) {
    const auto q = [](std::string_view s) {
        std::string r = "\"";
        for (const char c : s) {
            if (c == '\\' || c == '"') r += '\\';
            r += c;
        }
        return r + "\"";
    };
    const auto runs = [&](Command c) { return std::ranges::find(own, c) != own.end(); };
    std::string out;
    for (const Command c : own)
        out += "(defalias '" + std::string(wrapper_of(info(c).name)) + " (lambda () " + q(info(c).summary) +
               " (interactive) (eemacs--run-in-frontend " + q(info(c).name) + ")))";
    out += "(setq eemacs-command-titles '(";
    for (const auto& ci : commands()) {
        if (ci.name.empty() || ci.title.empty()) continue;
        std::string title(ci.title);
        if (title.ends_with("\u2026")) title.resize(title.size() - 3);   // "Open File…" matches "open file"
        std::string_view sym = wrapper_of(ci.name);   // what a beginner's palette runs
        if (sym.starts_with("eemacs-ui-") && !runs(ci.id)) sym = ci.name;
        out += "(" + std::string(sym) + " " + q(title) + " . " + q(ci.summary) + ")";
    }
    out += "))";
    // the same by what they are for (the Keyboard Shortcuts page)
    out += " (setq eemacs-command-groups '(";
    for (int cat = 0; cat <= std::to_underlying(Category::help); ++cat) {
        out += "(" + q(category_name(static_cast<Category>(cat)));
        for (const auto& ci : commands()) {
            if (std::to_underlying(ci.category) != cat || ci.name.empty() || ci.title.empty()) continue;
            std::string_view sym = wrapper_of(ci.name);
            if (sym.starts_with("eemacs-ui-") && !runs(ci.id)) sym = ci.name;
            out += " " + std::string(sym);
        }
        out += ")";
    }
    out += "))";
    // the Emacs command each beginner command stands in for: a menu's Cut
    // (kill-region) shows the key of what a beginner presses (eemacs-cut)
    out += " (setq eemacs-command-wrappers '(";
    for (const auto& [table, wrapper] : kWrappers) out += "(" + std::string(table) + " . " + std::string(wrapper) + ")";
    return "(progn " + out + ")))";
}

std::string_view beginner_name(Command c) noexcept { return wrapper_of(info(c).name); }

std::string command_lisp(Command c) {
    const std::string table(info(c).name), s(wrapper_of(table));
    const std::string run = s == table ? "'" + s : "(if (commandp '" + s + ") '" + s + " '" + table + ")";
    const std::string title(info(c).title.empty() ? info(c).name : info(c).title);
    return "(let ((c " + run + ")) (if (commandp c) (eemacs--run-command c) (message \"%s isn't available\" \"" + title + "\")))";
}

std::optional<Command> accelerator(const Naming& n, char key, bool shift) noexcept {
    if (!n.beginner() || !n.cmd_keys) return std::nullopt;
    for (const auto& ci : kCommands) {
        std::string_view k = ci.cua;
        if (k.empty()) continue;
        const bool s = k.starts_with("S-");
        if (s) k.remove_prefix(2);
        if (s == shift && k.size() == 1 && k[0] == key) return ci.id;
    }
    return std::nullopt;
}

std::string friendly_theme(std::string_view name) {
    if (const auto* spec = theme_spec(name)) return std::string(spec->title);   // "Rosé Pine", "SynthWave '84"
    if (name.starts_with("eemacs-")) name.remove_prefix(7);
    std::string out;
    for (const char c : name) {
        const bool first = out.empty() || out.back() == ' ';
        out += c == '-' ? ' ' : first && c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c;
    }
    return out;
}

std::string friendly_mode(std::string_view major) {
    if (major.starts_with("ELisp") || major == "Emacs-Lisp") return "Emacs Lisp";
    if (major == "Lisp Interaction") return "Scratchpad";
    if (major.starts_with("Dired")) return "Folder";
    if (major == "Fundamental") return "Plain Text";
    if (major == "eww") return "Reader";
    if (major == "nXML") return "XML";
    if (major == "Term" || major == "Term-Mode" || major.starts_with("Term:")) return "Terminal";
    // "Help-Mode", "Term-Mode": what Emacs calls a mode it has no nicer name for
    for (const std::string_view tail : {"-Mode", "-mode", " Mode", " mode"})
        if (major.size() > tail.size() && major.ends_with(tail)) return std::string(major.substr(0, major.size() - tail.size()));
    return std::string(major);
}

bool mode_checked(std::string_view friendly) {
    for (const std::string_view viewer : {"Archive", "Bytes", "Database", "Mail", "Folder"})
        if (friendly == viewer) return false;
    return true;
}

std::optional<std::vector<int>> orderless(std::string_view text, std::string_view input) {
    std::vector<int> hits;
    const auto lower = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
    std::size_t i = 0;
    while (i < input.size()) {
        while (i < input.size() && input[i] == ' ') ++i;
        std::size_t j = i;
        while (j < input.size() && input[j] != ' ') ++j;
        if (j == i) break;
        const std::string_view tok = input.substr(i, j - i);
        auto it = std::ranges::search(text, tok, {}, lower, lower);
        if (it.empty()) return std::nullopt;
        const auto at = static_cast<int>(it.begin() - text.begin());   // ASCII names
        for (int k = 0; k < static_cast<int>(tok.size()); ++k) hits.push_back(at + k);
        i = j;
    }
    return hits;
}

std::vector<CommandMatch> search_commands(const Naming& n, std::string_view input) {
    std::vector<CommandMatch> out;
    const auto keys = [&](Command c) {
        std::string k = keys_for(n, c);
        return k.empty() ? std::nullopt : std::optional<std::string>(std::move(k));
    };
    if (!n.beginner()) {
        for (const auto& c : kCommands)
            if (auto hits = orderless(c.name, input))
                out.push_back({c.id, std::string(c.name), std::string(c.doc), keys(c.id), std::nullopt, std::move(*hits)});
        return out;
    }
    // Titles grouped by category. The search still knows the Lisp name and
    // the summary, so `split-window` or "side by side" both find "Split
    // Right" (highlighted only where the title itself matched).
    for (int cat = 0; cat <= std::to_underlying(Category::help); ++cat)
        for (const auto& c : kCommands) {
            if (std::to_underlying(c.category) != cat) continue;
            auto hits = orderless(c.title, input);
            if (!hits && (orderless(c.name, input) || orderless(c.summary, input))) hits.emplace();
            if (!hits) continue;
            out.push_back({c.id, std::string(c.title), std::string(c.summary), keys(c.id),
                           std::string(category_name(c.category)), std::move(*hits)});
        }
    return out;
}

std::optional<Command> command_named(std::string_view text) noexcept {
    for (const auto& [table, wrapper] : kWrappers)
        if (text == wrapper) text = table;
    for (const auto& c : kCommands)
        if (c.name == text || c.title == text) return c.id;
    return std::nullopt;
}

std::span<const KeyBinding> c_x_map() noexcept {
    static constexpr auto map = std::to_array<KeyBinding>({
        {"0", "delete-window", "Close Pane", false, Command::delete_window},
        {"1", "delete-other-windows", "Close Other Panes", false, Command::delete_other_windows},
        {"2", "split-window-below", "Split Down", false, Command::split_below},
        {"3", "split-window-right", "Split Right", false, Command::split_right},
        {"o", "other-window", "Next Pane", false, Command::other_window},
        {"+", "balance-windows", "Even Out Panes", false, Command::balance_windows},
        {"b", "switch-to-buffer", "Switch Open File", false, Command::switch_buffer},
        {"k", "kill-buffer", "Close File", false, Command::kill_buffer},
        {"g", "magit-dispatch", "Git", false, Command::magit_status},
        {"h", "mark-whole-buffer", "Select All", false, Command::mark_whole_buffer},
        {"u", "undo", "Undo", false, Command::undo},
        {"(", "kmacro-start-macro", "Record Keystrokes", false, Command::record_macro},
        {"C-f", "find-file", "Open File", false, Command::find_file},
        {"C-s", "save-buffer", "Save", false, Command::save_buffer},
        {"C-c", "save-buffers-kill-terminal", "Quit", false, Command::quit},
        {"t", "tab", "Tabs", true, std::nullopt},
        {"r", "register", "Bookmarks & Clipboards", true, std::nullopt},
        {"v", "vc", "Version Control", true, std::nullopt},
        {"p", "project", "Project", true, std::nullopt},
        {"8", "insert-char", "Insert Symbol", true, std::nullopt},
    });
    return map;
}

std::span<const KeyBinding> prefix_map(std::string_view prefix) noexcept {
    static constexpr auto project = std::to_array<KeyBinding>({
        {"f", "project-find-file", "Quick Open", false, Command::quick_open},
        {"/", "eemacs-filter-project-panel", "Filter Files", false, Command::filter_tree},
    });
    static constexpr auto go = std::to_array<KeyBinding>({
        {"n", "flymake-goto-next-error", "Next Problem", false, Command::next_problem},
        {"p", "flymake-goto-prev-error", "Previous Problem", false, Command::prev_problem},
    });
    static constexpr auto user = std::to_array<KeyBinding>({
        {"t", "eemacs-next-theme", "Next Theme", false, Command::next_theme},
        {"!", "flymake-show-buffer-diagnostics", "Problems", false, Command::show_problems},
    });
    static constexpr auto tabs = std::to_array<KeyBinding>({
        {"2", "tab-new", "New Tab", false, Command::new_tab},
        {"0", "tab-close", "Close Tab", false, Command::close_tab},
        {"1", "tab-close-other", "Close Other Tabs", false, Command::close_other_tabs},
        {"o", "tab-next", "Next Tab", false, Command::next_tab},
        {"O", "tab-previous", "Previous Tab", false, Command::prev_tab},
    });
    static constexpr auto vc = std::to_array<KeyBinding>({
        {"v", "vc-next-action", "Commit", false, Command::vc_next_action},
        {"=", "vc-diff", "Show Changes", false, Command::vc_diff},
        {"]", "diff-hl-next-hunk", "Next Change", false, Command::next_change},
        {"[", "diff-hl-previous-hunk", "Previous Change", false, Command::prev_change},
        {"n", "diff-hl-revert-hunk", "Undo This Change", false, Command::revert_change},
    });
    if (prefix == "C-x") return c_x_map();
    if (prefix == "C-x v") return vc;
    if (prefix == "C-x t") return tabs;
    if (prefix == "C-x p") return project;
    if (prefix == "M-g") return go;
    if (prefix == "C-c") return user;
    return {};
}

const KeyBinding* binding_for(std::string_view prefix, std::string_view key) noexcept {
    for (const auto& b : prefix_map(prefix))
        if (b.key == key) return &b;
    return nullptr;
}

} // namespace eemacs::core
