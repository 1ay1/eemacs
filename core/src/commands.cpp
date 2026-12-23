// eemacs::core — the command table, key notation and search.

#include <eemacs/core/commands.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <utility>

namespace eemacs::core {

namespace {

// the Beginner command that does a table command's job anywhere: Format
// Document formats without a language server too (eemacs-keys.el)
constexpr std::pair<std::string_view, std::string_view> kWrappers[] = {
    {"eglot-format-buffer", "eemacs-format"}, {"eglot-rename", "eemacs-rename"},
    {"eglot-code-actions", "eemacs-quick-fix"}, {"project-find-file", "eemacs-quick-open"},
    {"save-buffer", "eemacs-save"}, {"kill-buffer", "eemacs-close"},
    {"kill-region", "eemacs-cut"}, {"kill-ring-save", "eemacs-copy"}, {"yank", "eemacs-paste"},
    {"save-buffers-kill-terminal", "eemacs-quit"}, {"mark-whole-buffer", "eemacs-select-all"},
    {"split-window-right", "eemacs-split-right"}, {"customize", "eemacs--settings"},
};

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
     "New Tab", "Open a new workspace tab", Category::tabs, "t"},
    {Command::close_tab, "tab-close", "C-x t 0", "Close the current tab",
     "Close Tab", "Close this workspace tab", Category::tabs, "S-w"},
    {Command::next_tab, "tab-next", "C-x t o", "Switch to the next tab",
     "Next Tab", "Go to the workspace tab on the right", Category::tabs, ""},
    {Command::prev_tab, "tab-previous", "C-x t O", "Switch to the previous tab",
     "Previous Tab", "Go to the workspace tab on the left", Category::tabs, ""},
    {Command::close_other_tabs, "tab-close-other", "C-x t 1", "Close all other tabs",
     "Close Other Tabs", "Keep only this workspace tab", Category::tabs, ""},
    {Command::toggle_profile, "eemacs-toggle-emacs-mode", "", "Toggle Lisp names and Emacs key notation",
     "Emacs Mode", "Show Lisp command names and Emacs key notation", Category::help, ""},
    {Command::welcome, "eemacs-welcome", "", "Show the welcome page",
     "Welcome Page", "Shortcuts and tips to get started", Category::help, ""},
    {Command::settings, "customize", "", "Customize eemacs: themes, display, keys",
     "Settings\u2026", "Change how eemacs looks and behaves", Category::appearance, ","},
    {Command::open_config, "eemacs-open-init-file", "", "Visit your init file",
     "Edit Settings as Lisp", "Open init.el, where every setting is a line of Lisp", Category::appearance, ""},
    {Command::choose_setup, "eemacs-choose-setup", "", "Choose between the beginner and Emacs setups",
     "Choose Your Setup\u2026", "New to Emacs, or know it already? Pick how eemacs talks to you", Category::help, ""},
    {Command::describe_mouse, "describe-mouse", "", "What the mouse can do here",
     "Mouse Guide", "Everything you can click, drag and scroll", Category::help, ""},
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

std::string keys_for(const Naming& n, Command c) {
    const CommandInfo& ci = info(c);
    // Beginners in a frontend with Zed's keys (eemacs-zed-mode) see them: on
    // ⌘ for a Mac keyboard, on Ctrl for a PC. ⌘ alone never collides with
    // Emacs, so a Mac shows it even without the mode. Otherwise: Emacs's binding.
    if (!n.beginner() || ci.cua.empty() || (!n.zed_keys && !n.cmd_keys)) return pretty_keys(ci.keys, n.style);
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

std::string command_titles_lisp() {
    const auto q = [](std::string_view s) {
        std::string r = "\"";
        for (const char c : s) {
            if (c == '\\' || c == '"') r += '\\';
            r += c;
        }
        return r + "\"";
    };
    std::string out = "(setq eemacs-command-titles '(";
    for (const auto& ci : commands()) {
        if (ci.name.empty() || ci.title.empty()) continue;
        std::string title(ci.title);
        if (title.ends_with("\u2026")) title.resize(title.size() - 3);   // "Open File…" matches "open file"
        std::string_view sym = ci.name;   // what a beginner's palette runs
        for (const auto& [table, wrapper] : kWrappers)
            if (sym == table) sym = wrapper;
        out += "(" + std::string(sym) + " " + q(title) + " . " + q(ci.summary) + ")";
    }
    out += "))";
    // the Emacs command each beginner command stands in for: a menu's Cut
    // (kill-region) shows the key of what a beginner presses (eemacs-cut)
    out += " (setq eemacs-command-wrappers '(";
    for (const auto& [table, wrapper] : kWrappers) out += "(" + std::string(table) + " . " + std::string(wrapper) + ")";
    return "(progn " + out + ")))";
}

std::string command_lisp(Command c) {
    std::string_view sym = info(c).name;
    for (const auto& [table, wrapper] : kWrappers)
        if (sym == table) sym = wrapper;
    const std::string s(sym);
    return "(if (commandp '" + s + ") (call-interactively #'" + s + ") (message \"%s isn't available\" '" + s + "))";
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

std::string friendly_mode(std::string_view major) {
    if (major.starts_with("ELisp") || major == "Emacs-Lisp") return "Emacs Lisp";
    if (major == "Lisp Interaction") return "Scratchpad";
    if (major == "Fundamental") return "Plain Text";
    return std::string(major);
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
