// demo — command table, menus, key maps, popup contents.

#include "demo/commands.hpp"

#include <algorithm>
#include <cctype>

namespace demo {

namespace {

constexpr auto kCommands = std::to_array<CommandInfo>({
    {Command::find_file,            "find-file",                 "C-x C-f", "Edit file FILENAME"},
    {Command::save_buffer,          "save-buffer",               "C-x C-s", "Save current buffer in visited file"},
    {Command::kill_buffer,          "kill-buffer",               "C-x k",   "Kill the buffer specified by BUFFER-OR-NAME"},
    {Command::switch_buffer,        "switch-to-buffer",          "C-x b",   "Display buffer in the selected window"},
    {Command::quit,                 "save-buffers-kill-terminal","C-x C-c", "Offer to save each buffer, then kill eemacs"},
    {Command::undo,                 "undo",                      "C-/",     "Undo some previous changes"},
    {Command::redo,                 "undo-redo",                 "C-?",     "Undo the last undo"},
    {Command::cut,                  "kill-region",               "C-w",     "Kill the text between point and mark"},
    {Command::copy,                 "kill-ring-save",            "M-w",     "Save the region as if killed"},
    {Command::paste,                "yank",                      "C-y",     "Reinsert the most recently killed text"},
    {Command::mark_whole_buffer,    "mark-whole-buffer",         "C-x h",   "Put point at beginning and mark at end"},
    {Command::split_below,          "split-window-below",        "C-x 2",   "Split the selected window, one above the other"},
    {Command::split_right,          "split-window-right",        "C-x 3",   "Split the selected window side by side"},
    {Command::delete_window,        "delete-window",             "C-x 0",   "Delete the selected window"},
    {Command::delete_other_windows, "delete-other-windows",      "C-x 1",   "Make the selected window fill its frame"},
    {Command::other_window,         "other-window",              "C-x o",   "Select another window in cyclic ordering"},
    {Command::balance_windows,      "balance-windows",           "C-x +",   "Make windows the same size"},
    {Command::load_theme,           "load-theme",                "",        "Load a custom theme"},
    {Command::next_theme,           "eemacs-next-theme",         "C-c t",   "Cycle to the next registered theme"},
    {Command::toggle_line_numbers,  "display-line-numbers-mode", "",        "Cycle line numbers: relative, absolute, off"},
    {Command::toggle_hl_line,       "hl-line-mode",              "",        "Highlight the current line"},
    {Command::toggle_scroll_bar,    "scroll-bar-mode",           "",        "Toggle the overview scroll bar"},
    {Command::toggle_tab_line,      "tab-line-mode",             "",        "Toggle the per-window tab line"},
    {Command::toggle_header_line,   "breadcrumb-mode",           "",        "Toggle the breadcrumb header line"},
    {Command::toggle_indent_guides, "indent-bars-mode",          "",        "Toggle indentation guides"},
    {Command::toggle_sideline,      "flymake-sideline-mode",     "",        "Show diagnostics at the end of their line"},
    {Command::magit_status,         "magit-dispatch",            "C-x g",   "Invoke a Magit command from a list"},
    {Command::complete_at_point,    "completion-at-point",       "M-/",     "Complete the symbol at point (corfu)"},
    {Command::eldoc,                "eldoc-box-help-at-point",   "C-h .",   "Show documentation for the thing at point"},
    {Command::record_macro,         "kmacro-start-macro",        "C-x (",   "Record subsequent keyboard input"},
    {Command::execute_command,      "execute-extended-command",  "M-x",     "Read a command name, then call it"},
    {Command::new_tab,              "tab-new",                   "C-x t 2", "Create a new tab"},
    {Command::close_tab,            "tab-close",                 "C-x t 0", "Close the current tab"},
    {Command::describe_mouse,       "describe-mouse",            "",        "What the mouse can do here"},
    {Command::about,                "about-eemacs",              "",        "Display information about eemacs"},
});

struct Builder {
    MenuSpec s;
    Builder& add(Command c, std::string_view label, menu::Check ck = menu::Check::none, bool en = true) {
        s.entries.emplace_back(menu::Item{std::string(label), std::string(info(c).keys), en, ck, false});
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

} // namespace

std::span<const CommandInfo> commands() noexcept { return kCommands; }

const CommandInfo& info(Command c) noexcept {
    for (const auto& ci : kCommands)
        if (ci.id == c) return ci;
    return kCommands.front();
}

MenuSpec menu_spec(const Model& m, MenuId id) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    Builder b;
    switch (std::to_underlying(id)) {
    case 0:
        b.add(Command::find_file, "Visit New File\u2026").add(Command::save_buffer, "Save")
         .add(Command::kill_buffer, "Close").sep()
         .add(Command::new_tab, "New Tab").add(Command::close_tab, "Close Tab").sep()
         .add(Command::split_below, "Split Window Below").add(Command::split_right, "Split Window Right")
         .add(Command::delete_window, "Remove Window").sep()
         .add(Command::quit, "Quit");
        break;
    case 1:
        b.add(Command::undo, "Undo").add(Command::redo, "Redo").sep()
         .add(Command::cut, "Cut", menu::Check::none, region)
         .add(Command::copy, "Copy", menu::Check::none, region)
         .add(Command::paste, "Paste").sep()
         .add(Command::mark_whole_buffer, "Select All");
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
        break;
    case 3:
        b.header("BUFFERS");
        for (const auto& buf : m.buffers) {
            const bool cur = w && w->buffer.name == buf.info.name;
            b.s.entries.emplace_back(menu::Item{buf.info.name, buf.info.modified ? "modified" : "", true,
                                                cur ? menu::Check::radio_on : menu::Check::radio_off});
            b.s.actions.emplace_back(Command::switch_buffer);
        }
        b.sep().add(Command::switch_buffer, "Switch to Buffer\u2026");
        break;
    case 4:
        b.add(Command::magit_status, "Version Control").add(Command::complete_at_point, "Complete at Point")
         .add(Command::eldoc, "Documentation at Point")
         .add(Command::record_macro, "Record Keyboard Macro", on(m.macro)).sep()
         .add(Command::execute_command, "Execute Command\u2026");
        break;
    default:
        b.add(Command::describe_mouse, "Mouse Guide").add(Command::about, "About eemacs");
        break;
    }
    return std::move(b.s);
}

MenuSpec context_spec(const Model& m) {
    const Window* w = sel(m);
    const bool region = w && w->vp.mark.has_value();
    Builder b;
    b.add(Command::undo, "Undo").sep()
     .add(Command::cut, "Cut", menu::Check::none, region)
     .add(Command::copy, "Copy", menu::Check::none, region)
     .add(Command::paste, "Paste").add(Command::mark_whole_buffer, "Select All").sep()
     .add(Command::complete_at_point, "Complete Here").add(Command::eldoc, "Show Documentation").sep()
     .add(Command::split_right, "Split Right").add(Command::split_below, "Split Below");
    return std::move(b.s);
}

std::span<const KeyBinding> c_x_map() noexcept {
    static constexpr auto map = std::to_array<KeyBinding>({
        {"0", "delete-window", false, Command::delete_window},
        {"1", "delete-other-windows", false, Command::delete_other_windows},
        {"2", "split-window-below", false, Command::split_below},
        {"3", "split-window-right", false, Command::split_right},
        {"o", "other-window", false, Command::other_window},
        {"+", "balance-windows", false, Command::balance_windows},
        {"b", "switch-to-buffer", false, Command::switch_buffer},
        {"k", "kill-buffer", false, Command::kill_buffer},
        {"g", "magit-dispatch", false, Command::magit_status},
        {"h", "mark-whole-buffer", false, Command::mark_whole_buffer},
        {"(", "kmacro-start-macro", false, Command::record_macro},
        {"C-f", "find-file", false, Command::find_file},
        {"C-s", "save-buffer", false, Command::save_buffer},
        {"C-c", "save-buffers-kill-terminal", false, Command::quit},
        {"t", "tab", true, std::nullopt},
        {"r", "register", true, std::nullopt},
        {"v", "vc", true, std::nullopt},
        {"p", "project", true, std::nullopt},
        {"8", "insert-char", true, std::nullopt},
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

std::vector<Candidate> candidates(const Model& m) {
    std::vector<Candidate> out;
    if (!m.minibuffer) return out;
    const auto& mb = *m.minibuffer;
    switch (mb.reading) {
    case Reading::command:
        for (const auto& c : commands())
            if (auto hits = orderless(c.name, mb.input))
                out.push_back({std::string(c.name), std::string(c.doc),
                               c.keys.empty() ? std::nullopt : std::optional<std::string>(c.keys),
                               std::nullopt, std::move(*hits)});
        break;
    case Reading::buffer:
        for (const auto& b : m.buffers)
            if (auto hits = orderless(b.info.name, mb.input))
                out.push_back({b.info.name, b.info.major_mode + " \u00B7 " + std::to_string(b.text->line_count()) + " lines",
                               std::nullopt, std::string("BUFFERS"), std::move(*hits)});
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
