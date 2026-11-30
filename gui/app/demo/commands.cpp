// demo — command table, menus, key maps, popup contents.

#include "demo/commands.hpp"

#include <algorithm>
#include <cctype>

namespace demo {

namespace {

// id, Lisp symbol, Emacs keys, docstring, | title, plain summary, category, platform accelerator
constexpr auto kCommands = std::to_array<CommandInfo>({
    {Command::find_file, "find-file", "C-x C-f", "Edit file FILENAME",
     "Open File\u2026", "Open a file from disk", Category::file, "o"},
    {Command::save_buffer, "save-buffer", "C-x C-s", "Save current buffer in visited file",
     "Save", "Save this file", Category::file, "s"},
    {Command::kill_buffer, "kill-buffer", "C-x k", "Kill the buffer specified by BUFFER-OR-NAME",
     "Close File", "Close the file you're looking at", Category::file, "w"},
    {Command::switch_buffer, "switch-to-buffer", "C-x b", "Display buffer in the selected window",
     "Go to File\u2026", "Jump to any open or recent file", Category::file, "p"},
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
    {Command::toggle_indent_guides, "indent-bars-mode", "", "Toggle indentation guides",
     "Indent Guides", "Draw lines that show nesting", Category::view, ""},
    {Command::toggle_sideline, "flymake-sideline-mode", "", "Show diagnostics at the end of their line",
     "Inline Problems", "Show errors and warnings next to the code", Category::view, ""},
    {Command::magit_status, "magit-dispatch", "C-x g", "Invoke a Magit command from a list",
     "Git\u2026", "Commit, push, pull, branch", Category::git, "S-g"},
    {Command::complete_at_point, "completion-at-point", "M-/", "Complete the symbol at point (corfu)",
     "Suggest Completions", "Finish the word you're typing", Category::code, ""},
    {Command::eldoc, "eldoc-box-help-at-point", "C-h .", "Show documentation for the thing at point",
     "Show Documentation", "Explain the thing under the cursor", Category::code, "i"},
    {Command::record_macro, "kmacro-start-macro", "C-x (", "Record subsequent keyboard input",
     "Record Keystrokes", "Record keys now, replay them later", Category::edit, ""},
    {Command::execute_command, "execute-extended-command", "M-x", "Read a command name, then call it",
     "Command Palette\u2026", "Search for any command by name", Category::help, "S-p"},
    {Command::new_tab, "tab-new", "C-x t 2", "Create a new tab",
     "New Tab", "Open a new workspace tab", Category::tabs, "t"},
    {Command::close_tab, "tab-close", "C-x t 0", "Close the current tab",
     "Close Tab", "Close this workspace tab", Category::tabs, "S-w"},
    {Command::toggle_profile, "eemacs-toggle-emacs-mode", "", "Toggle Lisp names and Emacs key notation",
     "Emacs Mode", "Show Lisp command names and Emacs key notation", Category::help, ""},
    {Command::welcome, "eemacs-welcome", "", "Show the welcome page",
     "Welcome Page", "Shortcuts and tips to get started", Category::help, ""},
    {Command::settings, "customize", "", "Customize eemacs: themes, display, keys",
     "Settings\u2026", "Change how eemacs looks and behaves", Category::appearance, ","},
    {Command::open_config, "eemacs-open-init-file", "C-c i", "Visit your init file",
     "Edit Settings as Lisp", "Open init.el, where every setting is a line of Lisp", Category::appearance, ""},
    {Command::choose_setup, "eemacs-choose-setup", "", "Choose between the beginner and Emacs setups",
     "Choose Your Setup\u2026", "New to Emacs, or know it already? Pick how eemacs talks to you", Category::help, ""},
    {Command::describe_mouse, "describe-mouse", "", "What the mouse can do here",
     "Mouse Guide", "Everything you can click, drag and scroll", Category::help, ""},
    {Command::about, "about-eemacs", "", "Display information about eemacs",
     "About eemacs", "Version and credits", Category::help, ""},
});

struct Builder {
    const Model& m;
    MenuSpec s;
    /// An item named by the command table, in the profile's words and keys.
    Builder& add(Command c, menu::Check ck = menu::Check::none, bool en = true) {
        return add(c, info(c).title, ck, en);
    }
    Builder& add(Command c, std::string_view label, menu::Check ck = menu::Check::none, bool en = true) {
        s.entries.emplace_back(menu::Item{std::string(label), keys_for(m, c), en, ck, false});
        s.actions.emplace_back(c);
        return *this;
    }
    Builder& sep() { s.entries.emplace_back(menu::Separator{}); s.actions.emplace_back(); return *this; }
    Builder& header(std::string_view h) {
        s.entries.emplace_back(menu::Header{std::string(h)});
        s.actions.emplace_back();
        return *this;
    }
};

[[nodiscard]] menu::Check on(bool b) { return b ? menu::Check::on : menu::Check::off; }

[[nodiscard]] const Window* sel(const Model& m) { return find_window(m.tree, m.selected); }

/// One Emacs key ("C-x", "M-w", "C-?") in a platform style.
[[nodiscard]] std::string pretty_key(std::string_view k, KeyStyle s) {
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
    if (shift) mods = (mac ? "\u21E7" : "Shift+") + mods;
    if (k == "RET") base = mac ? "\u21A9" : "Enter";
    else if (k == "SPC") base = "Space";
    else if (k == "TAB") base = mac ? "\u21E5" : "Tab";
    else if (k.size() == 1 && k[0] >= 'a' && k[0] <= 'z') base = std::string(1, static_cast<char>(k[0] - 'a' + 'A'));
    else base = std::string(k);
    return mods + base;
}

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

KeyStyle key_style(const Model& m) noexcept {
    if (!beginner(m)) return KeyStyle::emacs;
    return m.keymap == mayag::Keymap::mac ? KeyStyle::mac : KeyStyle::pc;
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

std::string keys_for(const Model& m, Command c) {
    const CommandInfo& ci = info(c);
    const KeyStyle s = key_style(m);
    // ⌘ shortcuts only on the Mac: Cmd never collides with an Emacs key.
    // On a PC, Ctrl IS Emacs's prefix, so beginners see the Emacs binding
    // in PC notation (Ctrl+X, Ctrl+S) — true, rather than a promise that
    // would break C-x.
    if (s != KeyStyle::mac || ci.cua.empty()) return pretty_keys(ci.keys, s);
    std::string_view k = ci.cua;
    const bool shift = k.starts_with("S-");
    if (shift) k.remove_prefix(2);
    return pretty_key(std::string("s-") + (shift ? "S-" : "") + std::string(k), s);
}

std::string_view label_for(const Model& m, Command c) noexcept {
    return beginner(m) ? info(c).title : info(c).name;
}

std::optional<Command> accelerator(const Model& m, const mayag::KeyEvent& k) {
    if (!beginner(m) || !k.mods.super || k.mods.ctrl || k.mods.alt) return std::nullopt;
    // Cmd only (see keys_for): every Emacs C-/M- key keeps working.
    for (const auto& ci : kCommands) {
        if (ci.cua.empty()) continue;
        std::string_view key = ci.cua;
        const bool shift = key.starts_with("S-");
        if (shift) key.remove_prefix(2);
        if (shift != k.mods.shift || key.size() != 1) continue;
        const char ch = key[0];
        const auto u = std::to_underlying(k.key);
        const bool letter = ch >= 'a' && ch <= 'z' && k.key >= mayag::Key::a && k.key <= mayag::Key::z &&
                            u - std::to_underlying(mayag::Key::a) == static_cast<unsigned>(ch - 'a');
        const bool slash = ch == '\\' && k.key == mayag::Key::backslash;
        const bool comma = ch == ',' && k.key == mayag::Key::comma;
        if (letter || slash || comma) return ci.id;
    }
    return std::nullopt;
}

std::string friendly_mode(std::string_view major) {
    if (major.starts_with("ELisp") || major == "Emacs-Lisp") return "Emacs Lisp";
    if (major == "Lisp Interaction") return "Scratchpad";
    if (major == "Fundamental") return "Plain Text";
    return std::string(major);
}

std::span<const std::string_view> menu_titles(const Model& m) noexcept {
    return beginner(m) ? std::span<const std::string_view>(kBeginnerMenuTitles)
                       : std::span<const std::string_view>(kMenuTitles);
}

MenuSpec menu_spec(const Model& m, MenuId id) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    const bool easy = beginner(m);
    Builder b{m};
    switch (std::to_underlying(id)) {
    case 0:
        if (easy) {
            b.add(Command::find_file).add(Command::switch_buffer).sep()
             .add(Command::save_buffer).add(Command::kill_buffer).sep()
             .add(Command::new_tab).add(Command::close_tab).sep()
             .add(Command::quit);
        } else {
            b.add(Command::find_file, "Visit New File\u2026").add(Command::save_buffer, "Save")
             .add(Command::kill_buffer, "Close").sep()
             .add(Command::new_tab, "New Tab").add(Command::close_tab, "Close Tab").sep()
             .add(Command::split_below, "Split Window Below").add(Command::split_right, "Split Window Right")
             .add(Command::delete_window, "Remove Window").sep()
             .add(Command::quit, "Quit");
        }
        break;
    case 1:
        b.add(Command::undo).add(Command::redo).sep()
         .add(Command::cut, menu::Check::none, region)
         .add(Command::copy, menu::Check::none, region)
         .add(Command::paste).sep()
         .add(Command::mark_whole_buffer);
        break;
    case 2:
        b.header("DISPLAY")
         .add(Command::toggle_line_numbers, "Line Numbers", on(w && w->display.numbers != LineNumbers::off))
         .add(Command::toggle_hl_line, "Highlight Current Line", on(w && w->display.hl_line))
         .add(Command::toggle_indent_guides, "Indent Guides", on(w && w->display.indent_guides))
         .add(Command::toggle_sideline, "Inline Diagnostics", on(w && w->display.sideline))
         .add(Command::toggle_scroll_bar, "Scroll Bar", on(w && w->display.scroll_bar))
         .add(Command::toggle_tab_line, "Tab Line", on(w && w->tabs.has_value()))
         .add(Command::toggle_header_line, "Breadcrumbs", on(w && w->header_line))
         .sep().header("APPEARANCE")
         .add(Command::load_theme, "Choose Theme\u2026").add(Command::next_theme, "Next Theme");
        if (easy) b.sep().add(Command::split_right).add(Command::split_below).add(Command::delete_window);
        b.sep().add(Command::settings);
        break;
    case 3:
        b.header(easy ? "OPEN FILES" : "BUFFERS");
        for (const auto& buf : m.buffers) {
            if (hidden_for(m, buf)) continue;
            const bool cur = w && w->buffer.name == buf.info.name;
            b.s.entries.emplace_back(menu::Item{buf.info.name, buf.info.modified ? (easy ? "unsaved" : "modified") : "", true,
                                                cur ? menu::Check::radio_on : menu::Check::radio_off});
            b.s.actions.emplace_back(Command::switch_buffer);
        }
        b.sep().add(Command::switch_buffer, easy ? "Go to File\u2026" : "Switch to Buffer\u2026");
        break;
    case 4:
        if (easy) {
            b.add(Command::execute_command).sep()
             .add(Command::magit_status).add(Command::complete_at_point).add(Command::eldoc)
             .add(Command::record_macro, on(m.macro));
        } else {
            b.add(Command::magit_status, "Version Control").add(Command::complete_at_point, "Complete at Point")
             .add(Command::eldoc, "Documentation at Point")
             .add(Command::record_macro, "Record Keyboard Macro", on(m.macro)).sep()
             .add(Command::execute_command, "Execute Command\u2026");
        }
        break;
    default:
        b.add(Command::welcome).add(Command::describe_mouse).sep()
         .add(Command::toggle_profile, easy ? menu::Check::off : menu::Check::on).add(Command::choose_setup).sep()
         .add(Command::about);
        break;
    }
    return std::move(b.s);
}

MenuSpec context_spec(const Model& m) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    Builder b{m};
    b.add(Command::undo).sep()
     .add(Command::cut, menu::Check::none, region)
     .add(Command::copy, menu::Check::none, region)
     .add(Command::paste).add(Command::mark_whole_buffer).sep()
     .add(Command::complete_at_point, "Complete Here").add(Command::eldoc, "Show Documentation").sep()
     .add(Command::split_right, "Split Right").add(Command::split_below, "Split Below");
    return std::move(b.s);
}

std::span<const KeyBinding> c_x_map() noexcept {
    static constexpr auto map = std::to_array<KeyBinding>({
        {"0", "delete-window", "Close Pane", false, Command::delete_window},
        {"1", "delete-other-windows", "Close Other Panes", false, Command::delete_other_windows},
        {"2", "split-window-below", "Split Down", false, Command::split_below},
        {"3", "split-window-right", "Split Right", false, Command::split_right},
        {"o", "other-window", "Next Pane", false, Command::other_window},
        {"+", "balance-windows", "Even Out Panes", false, Command::balance_windows},
        {"b", "switch-to-buffer", "Go to File", false, Command::switch_buffer},
        {"k", "kill-buffer", "Close File", false, Command::kill_buffer},
        {"g", "magit-dispatch", "Git", false, Command::magit_status},
        {"h", "mark-whole-buffer", "Select All", false, Command::mark_whole_buffer},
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

const std::vector<MagitGroup>& magit_groups() {
    static const std::vector<MagitGroup> g{
        {"Arguments", {{"-a", "Stage all modified", "--all", 0}, {"-e", "Allow empty", "--allow-empty", 1},
                       {"-v", "Show diff", "--verbose", 2}}},
        {"Create", {{"c", "Commit", "", {}}, {"e", "Extend", "", {}}, {"w", "Reword", "", {}}}},
        {"Edit HEAD", {{"a", "Amend", "", {}}, {"f", "Fixup", "", {}}, {"s", "Squash", "", {}}}},
        {"Transfer", {{"F", "Pull", "", {}}, {"P", "Push", "", {}}, {"f", "Fetch", "", {}}}},
    };
    return g;
}

const std::vector<CompletionItem>& corfu_items() {
    static const std::vector<CompletionItem> items{
        {"first", CompletionKind::variable, "const int", {0, 1}, "The first visible line, from the scroll offset."},
        {"floor", CompletionKind::function, "(float) -> float", {0}, "std::floor — round toward negative infinity."},
        {"font", CompletionKind::function, "(float) -> Font", {0}, "mayag::dsl::font — set the text size of an element."},
        {"FaceSpan", CompletionKind::type, "struct", {0}, "A face over bytes [beg, beg+len) of one line."},
        {"fill_column", CompletionKind::field, "std::optional<int>", {0}, "Display::fill_column — draw a rule at this column."},
        {"for", CompletionKind::keyword, "keyword", {0}, std::nullopt},
        {"format", CompletionKind::module, "<format>", {0}, std::nullopt},
        {"fori", CompletionKind::snippet, "for (int i = 0; i < n; ++i)", {0}, "Snippet: an indexed for loop."},
        {"frame", CompletionKind::function, "(const Model&) -> Frame", {0}, "Project the model into the widget tree."},
        {"fragment", CompletionKind::text, "dabbrev", {0}, std::nullopt},
    };
    return items;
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

bool hidden_for(const Model& m, const Buffer& b) noexcept {
    // Internal *buffers* and Lisp files are Emacs plumbing: a beginner never
    // needs to see them (Help › Emacs Mode brings them back).
    return beginner(m) && (b.info.name.starts_with('*') || b.text->lang == Lang::elisp);
}

std::vector<Command> welcome_commands(const Model& m) {
    std::vector<Command> out{Command::execute_command, Command::find_file, Command::switch_buffer,
                             Command::split_right, Command::settings, Command::magit_status};
    out.push_back(Command::toggle_profile);   // the footer link
    (void)m;
    return out;
}

std::vector<const Buffer*> welcome_recent(const Model& m) {
    std::vector<const Buffer*> out;
    for (const auto& b : m.buffers)
        if (!hidden_for(m, b) && !is_page(b.info.name)) out.push_back(&b);
    return out;
}

Page welcome_page(const Model& m) {
    using I = mayag::dsl::Icon;
    const bool easy = beginner(m);
    Page p{.title = "Welcome to eemacs",
           .tagline = easy ? "A fast, beautiful editor with the power of Emacs underneath. "
                             "Everything is a click or a search away \u2014 no Lisp required."
                           : "Emacs, drawn on the GPU. Every key, every command, every buffer \u2014 "
                             "with a modern face."};
    const auto cmds = welcome_commands(m);
    const I icons[] = {I::command, I::folder_open, I::files, I::split_h, I::settings, I::git_branch};
    for (std::size_t i = 0; i + 1 < cmds.size(); ++i) {
        const CommandInfo& ci = info(cmds[i]);
        std::string title(easy ? ci.title : ci.name);
        if (easy && title.ends_with("\u2026")) title.resize(title.size() - 3);
        p.actions.push_back({icons[i], std::move(title), std::string(easy ? ci.summary : ci.doc),
                             keys_for(m, cmds[i])});
    }
    for (const Buffer* b : welcome_recent(m)) {
        std::string where;
        for (const auto& d : b->info.dirs) where += (where.empty() ? "" : "/") + d;
        p.recent.push_back({b->info.name, where.empty() ? "open" : where});
    }
    p.footer = easy ? "Coming from Emacs?" : "Prefer plain names and \u2318 shortcuts?";
    p.footer_link = easy ? "Turn on Emacs Mode" : "Turn off Emacs Mode";
    p.footer_action = static_cast<int>(cmds.size()) - 1;
    return p;
}

bool is_page(std::string_view buffer) noexcept { return buffer == "Welcome" || buffer == "Settings"; }

Chooser setup_chooser(const Model& m, int selected) {
    using I = mayag::dsl::Icon;
    const bool mac = m.keymap == mayag::Keymap::mac;
    return Chooser{
        .title = "How do you want to use eemacs?",
        .subtitle = "Same editor, same power \u2014 this only changes how it talks to you.",
        .options = {
            {I::sparkles, "I'm new to Emacs", "Plain names, familiar shortcuts and a start page. No Lisp in sight.",
             {std::string("Commands like \u201CSplit Right\u201D and \u201CSave\u201D"),
              mac ? std::string("\u2318S, \u2318O, \u2318Z \u2014 the shortcuts you know")
                  : std::string("Shortcuts shown the way your keyboard writes them"),
              std::string("Settings with switches, not code")}},
            {I::terminal, "I know Emacs", "Lisp command names, C-x notation, *scratch* and your init.el.",
             {std::string("M-x with every symbol, which-key, magit"), std::string("Every Emacs key, exactly as you expect"),
              std::string("The modern look, none of the hand-holding")}},
        },
        .selected = selected,
        .hint = "You can switch any time in Settings.",
    };
}

void choose_setup(Model& m, int option) {
    m.overlay = overlay::None{};
    set_profile(m, option == 1 ? Profile::emacs : Profile::beginner);
    message(m, option == 1 ? "Emacs setup \u2014 M-x, C-x and init.el are all yours"
                           : "You're set. " + keys_for(m, Command::execute_command) + " finds any command.",
            echo::Severity::success);
}

std::vector<Command> page_commands(const Model& m, std::string_view page) {
    if (page == "Settings") return {Command::open_config};
    return welcome_commands(m);
}

namespace {

// ── the settings table ─────────────────────────────────────────────────────────
//
// One row per setting. `get` reads the current value, `set` writes it to
// every code pane (pages keep their own look), `lisp` is the line of Emacs
// Lisp the setting stands for — shown in Emacs Mode, so the page teaches
// the init file instead of hiding it.

using Get  = int (*)(const Model&);
using Set  = void (*)(Model&, int);
using Lisp = std::string (*)(int);

struct SettingDef {
    std::string_view                group, title, summary;
    std::vector<std::string_view>   options;   // empty: switch
    Get                             get;
    Set                             set;
    Lisp                            lisp;
    bool                            themes = false;
};

/// The pane settings are read from: the selected one if it shows code, else the first that does.
[[nodiscard]] const Window* code_window(const Model& m) {
    if (const Window* w = find_window(m.tree, m.selected); w && !is_page(w->buffer.name)) return w;
    const Window* out = nullptr;
    for_each_window(m.tree, [&](const Window& w) { if (!out && !is_page(w.buffer.name)) out = &w; });
    return out;
}

template <class F> void each_code_window(Model& m, F&& f) {
    for_each_window(m.tree, [&](Window& w) { if (!is_page(w.buffer.name)) f(w); });
}

[[nodiscard]] Display shown(const Model& m) {
    const Window* w = code_window(m);
    return w ? w->display : Display{};
}

[[nodiscard]] std::string mode_line(std::string_view mode, int on) {
    return "(" + std::string(mode) + (on ? " 1)" : " -1)");
}

const std::vector<SettingDef>& setting_defs() {
    static const std::vector<SettingDef> defs = [] {
        std::vector<SettingDef> d;
        std::vector<std::string_view> theme_names;
        for (const auto* t : themes::all()) theme_names.push_back(t->name);
        d.push_back({"APPEARANCE", "Theme", "Colours for the whole window. Every theme is checked for readable contrast.",
                     theme_names,
                     [](const Model& m) { return static_cast<int>(m.theme); },
                     [](Model& m, int v) { apply_theme(m, static_cast<std::size_t>(v)); },
                     [](int v) { return "(load-theme '" + std::string(themes::all()[static_cast<std::size_t>(v)]->name) + " t)"; },
                     true});
        d.push_back({"EDITOR", "Line numbers", "Relative numbers count from the cursor \u2014 handy for jumping.",
                     {"Relative", "Absolute", "Off"},
                     [](const Model& m) {
                         const auto n = shown(m).numbers;
                         return n == LineNumbers::relative ? 0 : n == LineNumbers::absolute ? 1 : 2;
                     },
                     [](Model& m, int v) {
                         each_code_window(m, [&](Window& w) {
                             w.display.numbers = v == 0 ? LineNumbers::relative : v == 1 ? LineNumbers::absolute
                                                                                         : LineNumbers::off;
                         });
                     },
                     [](int v) {
                         return v == 2 ? std::string("(global-display-line-numbers-mode -1)")
                                       : std::string("(setq display-line-numbers-type ") +
                                             (v == 0 ? "'relative)" : "t)");
                     }});
        d.push_back({"EDITOR", "Highlight current line", "Shade the line the cursor is on.", {},
                     [](const Model& m) { return int(shown(m).hl_line); },
                     [](Model& m, int v) { each_code_window(m, [&](Window& w) { w.display.hl_line = v; }); },
                     [](int v) { return mode_line("global-hl-line-mode", v); }});
        d.push_back({"EDITOR", "Indent guides", "Thin lines that show how code is nested.", {},
                     [](const Model& m) { return int(shown(m).indent_guides); },
                     [](Model& m, int v) { each_code_window(m, [&](Window& w) { w.display.indent_guides = v; }); },
                     [](int v) { return mode_line("indent-bars-mode", v); }});
        d.push_back({"EDITOR", "Line length guide", "A faint rule at column 80.", {},
                     [](const Model& m) { return int(shown(m).fill_column.has_value()); },
                     [](Model& m, int v) {
                         each_code_window(m, [&](Window& w) {
                             w.display.fill_column = v ? std::optional<int>(80) : std::nullopt;
                         });
                     },
                     [](int v) { return mode_line("global-display-fill-column-indicator-mode", v); }});
        d.push_back({"EDITOR", "Show trailing spaces", "Mark spaces left at the end of a line.", {},
                     [](const Model& m) { return int(shown(m).trailing_whitespace); },
                     [](Model& m, int v) {
                         each_code_window(m, [&](Window& w) { w.display.trailing_whitespace = v; });
                     },
                     [](int v) { return std::string("(setq-default show-trailing-whitespace ") + (v ? "t)" : "nil)"); }});
        d.push_back({"CODE", "Inline problems", "Show errors and warnings at the end of their line.", {},
                     [](const Model& m) { return int(shown(m).sideline); },
                     [](Model& m, int v) { each_code_window(m, [&](Window& w) { w.display.sideline = v; }); },
                     [](int v) { return mode_line("flymake-sideline-mode", v); }});
        d.push_back({"CODE", "Overview scroll bar", "A scroll bar that marks problems, changes and matches.", {},
                     [](const Model& m) { return int(shown(m).scroll_bar); },
                     [](Model& m, int v) { each_code_window(m, [&](Window& w) { w.display.scroll_bar = v; }); },
                     [](int v) { return mode_line("scroll-bar-mode", v); }});
        d.push_back({"LAYOUT", "File tabs", "Open files as tabs above each pane.", {},
                     [](const Model& m) { const Window* w = code_window(m); return int(w && w->tabs.has_value()); },
                     [](Model& m, int v) {
                         std::vector<TabLine::Tab> tabs;
                         for (const auto& b : m.buffers)
                             if (!hidden_for(m, b)) tabs.push_back({b.info.name, b.info.modified});
                         for_each_window(m.tree, [&](Window& w) {
                             if (v) { if (!w.tabs) w.tabs = tabs; } else w.tabs.reset();
                         });
                     },
                     [](int v) { return mode_line("global-tab-line-mode", v); }});
        d.push_back({"LAYOUT", "Breadcrumbs", "Folder \u203A file \u203A function above the code.", {},
                     [](const Model& m) { const Window* w = code_window(m); return int(w && w->header_line); },
                     [](Model& m, int v) { each_code_window(m, [&](Window& w) { w.header_line = v; }); },
                     [](int v) { return mode_line("breadcrumb-mode", v); }});
        d.push_back({"KEYBOARD", "Emacs Mode",
                     "Lisp command names, C-x key notation, *scratch* and init.el. "
                     "Every Emacs key works either way.", {},
                     [](const Model& m) { return int(!beginner(m)); },
                     [](Model& m, int v) { set_profile(m, v ? Profile::emacs : Profile::beginner); },
                     [](int v) { return mode_line("eemacs-emacs-mode", v); }});
        return d;
    }();
    return defs;
}

} // namespace

Page settings_page(const Model& m) {
    const bool easy = beginner(m);
    Page p{.title = "Settings",
           .tagline = easy ? "Changes apply right away and to every file."
                           : "Every switch here is an ordinary Emacs variable \u2014 the Lisp is shown under each one."};
    p.badge = mayag::dsl::Icon::settings;
    for (const auto& d : setting_defs()) {
        if (p.settings.empty() || p.settings.back().heading != d.group) p.settings.push_back({std::string(d.group), {}});
        const int v = d.get(m);
        Page::Setting s{.title = std::string(d.title), .summary = std::string(d.summary), .value = v,
                        .themes = d.themes};
        for (auto o : d.options) s.options.emplace_back(o);
        if (!easy) s.lisp = d.lisp(v);
        p.settings.back().items.push_back(std::move(s));
    }
    if (!easy) {
        p.footer = "Rather write it yourself?";
        p.footer_link = "Open init.el";
        p.footer_action = 0;
    } else {
        p.footer = "Settings save automatically.";
    }
    return p;
}

void apply_setting(Model& m, int index, int option) {
    const auto& defs = setting_defs();
    if (index < 0 || index >= static_cast<int>(defs.size())) return;
    const SettingDef& d = defs[static_cast<std::size_t>(index)];
    const int v = d.options.empty() ? !d.get(m) : option;
    d.set(m, v);
    if (!d.themes && d.title != "Emacs Mode")
        message(m, beginner(m) ? std::string(d.title) + (d.options.empty() ? (v ? " on" : " off") : ": " + std::string(d.options[static_cast<std::size_t>(v)]))
                               : d.lisp(v),
                echo::Severity::success);
}

std::string welcome_text(const Model& m) {
    const auto k = [&](Command c) { return keys_for(m, c); };
    const auto row = [](std::string keys, std::string_view what) {
        const int pad = std::max(2, 14 - col_count(keys));
        return "    " + keys + std::string(static_cast<std::size_t>(pad), ' ') + std::string(what) + "\n";
    };
    std::string s = "# Welcome to eemacs\n\n"
                    "A fast, modern editor with the power of Emacs underneath.\n"
                    "Everything is in the menus and the command palette \u2014 no Lisp required.\n\n"
                    "## Get started\n\n";
    s += row(k(Command::execute_command), "Search every command");
    s += row(k(Command::find_file), "Open a file");
    s += row(k(Command::switch_buffer), "Go to an open file");
    s += row(k(Command::save_buffer), "Save");
    s += row(k(Command::undo), "Undo");
    s += "\n## Panes\n\n";
    s += row(k(Command::split_right), "Split right");
    s += row("Drag", "a divider to resize it; double-click to even out");
    s += "\n## Tips\n\n"
         "- Right-click anywhere for actions on the spot.\n"
         "- Hover over anything to see what it does and its shortcut.\n"
         "- Esc always cancels.\n\n"
         "## Coming from Emacs?\n\n"
         "Turn on Help \u203A Emacs Mode for Lisp command names, C-x key notation\n"
         "and your *scratch* buffer. Every Emacs key works in both modes.\n";
    return s;
}

std::vector<Candidate> candidates(const Model& m) {
    std::vector<Candidate> out;
    if (!m.minibuffer) return out;
    const auto& mb = *m.minibuffer;
    const bool easy = beginner(m);
    switch (mb.reading) {
    case Reading::command:
        if (!easy) {
            for (const auto& c : commands())
                if (auto hits = orderless(c.name, mb.input))
                    out.push_back({std::string(c.name), std::string(c.doc),
                                   c.keys.empty() ? std::nullopt : std::optional<std::string>(c.keys),
                                   std::nullopt, std::move(*hits)});
            break;
        }
        // Beginner: plain titles grouped by category. The search still knows
        // the Lisp name and the summary, so `split-window` or "side by side"
        // both find "Split Right" (highlighted only where the title matched).
        for (int cat = 0; cat <= std::to_underlying(Category::help); ++cat)
            for (const auto& c : commands()) {
                if (std::to_underlying(c.category) != cat) continue;
                auto hits = orderless(c.title, mb.input);
                if (!hits && (orderless(c.name, mb.input) || orderless(c.summary, mb.input))) hits.emplace();
                if (!hits) continue;
                const std::string keys = keys_for(m, c.id);
                out.push_back({std::string(c.title), std::string(c.summary),
                               keys.empty() ? std::nullopt : std::optional<std::string>(keys),
                               std::string(category_name(c.category)), std::move(*hits)});
            }
        break;
    case Reading::buffer:
        for (const auto& b : m.buffers)
            if (auto hits = orderless(b.info.name, mb.input); hits && !hidden_for(m, b))
                out.push_back({b.info.name,
                               (easy ? friendly_mode(b.info.major_mode) : b.info.major_mode) + " \u00B7 " +
                                   std::to_string(b.text->line_count()) + " lines",
                               std::nullopt, std::string(easy ? "OPEN FILES" : "BUFFERS"), std::move(*hits)});
        for (std::string_view f : {"gui/CMakeLists.txt", "gui/include/eemacs/gui/gui.hpp", "gui/src/frame/frame.cpp",
                                   "tui/src/frame/frame.cpp"})
            if (auto hits = orderless(f, mb.input))
                out.push_back({std::string(f), "~/Projects/eemacs", std::nullopt, std::string("RECENT FILES"),
                               std::move(*hits)});
        break;
    case Reading::theme:
        for (const auto* t : themes::all())
            if (auto hits = orderless(t->name, mb.input))
                out.push_back({std::string(t->name), t->chrome.mode == mayag::Mode::dark ? "dark" : "light",
                               std::nullopt, std::nullopt, std::move(*hits)});
        break;
    }
    return out;
}

} // namespace demo
