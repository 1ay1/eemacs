// eemacs::core — the settings table.

#include <eemacs/core/settings.hpp>

namespace eemacs::core {

namespace {

const std::vector<SettingInfo>& table() {
    static const std::vector<SettingInfo> t = {
        {Setting::theme, "APPEARANCE", "Theme",
         "Colours for the whole window. Every theme is checked for readable contrast.", {}, true},
        {Setting::line_numbers, "EDITOR", "Line numbers",
         "Relative numbers count from the cursor \u2014 handy for jumping.", {"Relative", "Absolute", "Off"}},
        {Setting::hl_line, "EDITOR", "Highlight current line", "Shade the line the cursor is on.", {}},
        {Setting::indent_guides, "EDITOR", "Indent guides", "Thin lines that show how code is nested.", {}},
        {Setting::fill_column, "EDITOR", "Line length guide", "A faint rule at column 80.", {}},
        {Setting::trailing_ws, "EDITOR", "Show trailing spaces", "Mark spaces left at the end of a line.", {}},
        {Setting::sideline, "CODE", "Inline problems", "Show errors and warnings at the end of their line.", {}},
        {Setting::scroll_bar, "CODE", "Overview scroll bar", "A scroll bar that marks problems, changes and matches.", {}},
        {Setting::file_tabs, "LAYOUT", "File tabs", "Open files as tabs above each pane.", {}},
        {Setting::breadcrumbs, "LAYOUT", "Breadcrumbs", "Folder \u203A file \u203A function above the code.", {}},
        {Setting::project_panel, "LAYOUT", "Project panel", "Your project's files on the left.", {}},
        {Setting::emacs_mode, "KEYBOARD", "Emacs Mode",
         "Lisp command names, C-x key notation, *scratch* and init.el. Every Emacs key works either way.", {}},
    };
    return t;
}

[[nodiscard]] std::string mode(std::string_view m, int on) { return "(" + std::string(m) + (on ? " 1)" : " -1)"); }

} // namespace

std::span<const SettingInfo> settings() noexcept { return table(); }

const SettingInfo& info(Setting s) noexcept {
    for (const auto& i : table())
        if (i.id == s) return i;
    return table().front();
}

std::string_view setting_key(Setting s) noexcept {
    switch (s) {
    case Setting::theme:         return "theme";
    case Setting::line_numbers:  return "line_numbers";
    case Setting::hl_line:       return "highlight_current_line";
    case Setting::indent_guides: return "indent_guides";
    case Setting::fill_column:   return "line_length_guide";
    case Setting::trailing_ws:   return "show_trailing_spaces";
    case Setting::sideline:      return "inline_problems";
    case Setting::scroll_bar:    return "overview_scroll_bar";
    case Setting::file_tabs:     return "file_tabs";
    case Setting::breadcrumbs:   return "breadcrumbs";
    case Setting::project_panel: return "project_panel";
    case Setting::emacs_mode:    return "emacs_mode";
    }
    return "";
}

std::string lisp_for(Setting s, int v, std::string_view theme_name) {
    switch (s) {
    case Setting::theme:         return "(load-theme '" + std::string(theme_name) + " t)";
    case Setting::line_numbers:
        return v == 2 ? std::string("(global-display-line-numbers-mode -1)")
                      : std::string("(setq display-line-numbers-type ") + (v == 0 ? "'relative)" : "t)");
    case Setting::hl_line:       return mode("global-hl-line-mode", v);
    case Setting::indent_guides: return mode("indent-bars-mode", v);
    case Setting::fill_column:   return mode("global-display-fill-column-indicator-mode", v);
    case Setting::trailing_ws:   return std::string("(setq-default show-trailing-whitespace ") + (v ? "t)" : "nil)");
    case Setting::sideline:      return mode("flymake-sideline-mode", v);
    case Setting::scroll_bar:    return mode("scroll-bar-mode", v);
    case Setting::file_tabs:     return mode("global-tab-line-mode", v);
    case Setting::breadcrumbs:   return mode("breadcrumb-mode", v);
    case Setting::project_panel: return v ? std::string("(treemacs)") : std::string("(treemacs-quit)");
    case Setting::emacs_mode:    return mode("eemacs-emacs-mode", v);
    }
    return {};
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
