// eemacs::core — the settings table, and the Emacs variables behind it.

#include <eemacs/core/settings.hpp>

#include <cstdlib>

namespace eemacs::core {

namespace {

const std::vector<SettingInfo>& table() {
    static const std::vector<SettingInfo> t = {
        {.id = Setting::theme, .group = "APPEARANCE", .title = "Theme",
         .summary = "Colours for the whole window. Every theme is checked for readable contrast.",
         .themes = true, .aliases = {"load-theme", "eemacs-theme"}},
        {.id = Setting::line_numbers, .group = "EDITOR", .title = "Line numbers",
         .summary = "Relative numbers count from the cursor \u2014 handy for jumping.",
         .options = {"Relative", "Absolute", "Off"},
         .symbol = "display-line-numbers-type", .values = {"'relative", "t", "nil"}},
        {.id = Setting::hl_line, .group = "EDITOR", .title = "Highlight current line",
         .summary = "Shade the line the cursor is on.",
         .symbol = "global-hl-line-mode", .values = {"nil", "t"}, .aliases = {"hl-line-mode"}},
        {.id = Setting::indent_guides, .group = "EDITOR", .title = "Indent guides",
         .summary = "Thin lines that show how code is nested.",
         .symbol = "eemacs-indent-guides", .values = {"nil", "t"}, .aliases = {"indent-bars-mode"}},
        {.id = Setting::fill_column, .group = "EDITOR", .title = "Line length guide",
         .summary = "A faint rule at column 80.",
         .symbol = "global-display-fill-column-indicator-mode", .values = {"nil", "t"},
         .aliases = {"display-fill-column-indicator-mode"}},
        {.id = Setting::trailing_ws, .group = "EDITOR", .title = "Show trailing spaces",
         .summary = "Mark spaces left at the end of a line.",
         .symbol = "show-trailing-whitespace", .values = {"nil", "t"}},
        {.id = Setting::sideline, .group = "CODE", .title = "Inline problems",
         .summary = "Show errors and warnings at the end of their line.",
         .symbol = "eemacs-inline-problems", .values = {"nil", "t"}, .aliases = {"flymake-sideline-mode"}},
        {.id = Setting::scroll_bar, .group = "CODE", .title = "Overview scroll bar",
         .summary = "A scroll bar that marks problems, changes and matches.",
         .symbol = "scroll-bar-mode", .values = {"nil", "'right"}},
        {.id = Setting::file_tabs, .group = "LAYOUT", .title = "File tabs",
         .summary = "Open files as tabs above each pane.",
         .symbol = "global-tab-line-mode", .values = {"nil", "t"}, .aliases = {"tab-line-mode"}},
        {.id = Setting::breadcrumbs, .group = "LAYOUT", .title = "Breadcrumbs",
         .summary = "Folder \u203A file \u203A function above the code.",
         .symbol = "eemacs-breadcrumbs", .values = {"nil", "t"}, .aliases = {"breadcrumb-mode"}},
        {.id = Setting::project_panel, .group = "LAYOUT", .title = "Project panel",
         .summary = "Your project's files on the left.",
         .symbol = "eemacs-project-panel", .values = {"nil", "t"}},
        {.id = Setting::emacs_mode, .group = "KEYBOARD", .title = "Emacs Mode",
         .summary = "Lisp command names, C-x key notation, *scratch* and init.el. Every Emacs key works either way.",
         .symbol = "eemacs-profile", .values = {"'beginner", "'emacs"}},
    };
    return t;
}

[[nodiscard]] std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

} // namespace

std::span<const SettingInfo> settings() noexcept { return table(); }

const SettingInfo& info(Setting s) noexcept {
    for (const auto& i : table())
        if (i.id == s) return i;
    return table().front();
}

std::string_view setting_symbol(Setting s, Frontend f) noexcept {
    if (s == Setting::theme) return f == Frontend::gui ? "eemacs-gui-theme" : "eemacs-tui-theme";
    return info(s).symbol;
}

std::string setting_value(Setting s, int v, std::string_view theme_name) {
    if (s == Setting::theme) return "'" + std::string(theme_name);
    const auto& vals = info(s).values;
    const auto k = static_cast<std::size_t>(v);
    return std::string(k < vals.size() ? vals[k] : std::string_view("nil"));
}

std::optional<int> setting_parse(Setting s, std::string_view lisp) {
    lisp = trim(lisp);
    if (s == Setting::theme || lisp.empty()) return std::nullopt;
    const auto& i = info(s);
    for (std::size_t k = 0; k < i.values.size(); ++k)
        if (i.values[k] == lisp) return static_cast<int>(k);
    if (i.options.empty()) {
        // a switch: any non-nil value turns it on; a minor-mode argument
        // follows Emacs (positive enables, zero or negative disables)
        if (lisp == "nil") return 0;
        char* end = nullptr;
        const std::string str(lisp);
        const long n = std::strtol(str.c_str(), &end, 10);
        if (end && *end == '\0') return n > 0 ? 1 : 0;
        return 1;
    }
    return std::nullopt;
}

std::string lisp_unquote(std::string_view lisp) {
    lisp = trim(lisp);
    if (!lisp.empty() && lisp.front() == '\'') lisp.remove_prefix(1);
    if (lisp.size() >= 2 && lisp.front() == '"' && lisp.back() == '"') lisp = lisp.substr(1, lisp.size() - 2);
    return std::string(lisp);
}

std::string lisp_for(Setting s, int v, std::string_view theme_name) {
    if (s == Setting::theme) return "(load-theme '" + std::string(theme_name) + " t)";
    return "(setopt " + std::string(info(s).symbol) + " " + setting_value(s, v) + ")";
}

std::string setting_message(Setting s, int v, bool beginner) {
    if (s == Setting::theme || s == Setting::emacs_mode) return {};
    if (!beginner) return lisp_for(s, v);
    const SettingInfo& i = info(s);
    if (i.options.empty()) return std::string(i.title) + (v ? " on" : " off");
    const auto k = static_cast<std::size_t>(v);
    return std::string(i.title) + ": " + std::string(k < i.options.size() ? i.options[k] : std::string_view("?"));
}

} // namespace eemacs::core
