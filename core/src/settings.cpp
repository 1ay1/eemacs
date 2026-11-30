// eemacs::core — the settings table, and the Emacs variables behind it.

#include <eemacs/core/settings.hpp>

#include <cmath>
#include <cstdlib>

namespace eemacs::core {

namespace {

const std::vector<SettingInfo>& table() {
    // Page order: Appearance, Editor, Window, Keyboard. Within a tab, by heading.
    static const std::vector<SettingInfo> t = {
        // ── Appearance ──────────────────────────────────────────────────────
        {.id = Setting::theme, .tab = "Appearance", .group = "THEME", .title = "Theme",
         .summary = "Colours for the whole window. Every theme is checked for readable contrast.",
         .themes = true, .aliases = {"load-theme", "eemacs-theme"}},
        {.id = Setting::ui_font_size, .tab = "Appearance", .group = "TEXT", .title = "Interface text size",
         .summary = "Menus, tabs, the status bar and popups.",
         .options = {"Small", "Medium", "Large", "Larger"},
         .symbol = "eemacs-ui-font-size", .values = {"12", "13", "14", "16"}, .tui = false, .fallback = 1},
        {.id = Setting::code_font_size, .tab = "Appearance", .group = "TEXT", .title = "Code text size",
         .summary = "The text of your files.",
         .options = {"12", "13", "14", "16", "18"},
         .symbol = "eemacs-code-font-size", .values = {"12", "13", "14", "16", "18"},
         .aliases = {"eemacs-font-size"}, .tui = false, .fallback = 2},
        {.id = Setting::line_spacing, .tab = "Appearance", .group = "TEXT", .title = "Line spacing",
         .summary = "Room between lines of code.",
         .options = {"Compact", "Normal", "Relaxed"},
         .symbol = "line-spacing", .values = {"0", "0.25", "0.5"}, .tui = false, .fallback = 1},
        {.id = Setting::cursor_style, .tab = "Appearance", .group = "TEXT", .title = "Cursor",
         .summary = "How the cursor is drawn in code.",
         .options = {"Block", "Bar", "Underline"},
         .symbol = "cursor-type", .values = {"'box", "'bar", "'hbar"}, .tui = false},
        {.id = Setting::corners, .tab = "Appearance", .group = "SHAPE", .title = "Corners",
         .summary = "How rounded panels, cards and popups are.",
         .options = {"Square", "Soft", "Round"},
         .symbol = "eemacs-corners", .values = {"'square", "'soft", "'round"}, .tui = false, .fallback = 1},
        {.id = Setting::shadows, .tab = "Appearance", .group = "SHAPE", .title = "Shadows",
         .summary = "Popups and menus float above the window on a soft shadow.",
         .symbol = "eemacs-shadows", .values = {"nil", "t"}, .tui = false, .fallback = 1},
        {.id = Setting::animations, .tab = "Appearance", .group = "SHAPE", .title = "Animations",
         .summary = "Things glide into place. Off for no motion at all.",
         .symbol = "eemacs-animations", .values = {"nil", "t"}, .tui = false, .fallback = 1},

        // ── Editor ──────────────────────────────────────────────────────────
        {.id = Setting::line_numbers, .tab = "Editor", .group = "LINES", .title = "Line numbers",
         .summary = "Relative numbers count from the cursor \u2014 handy for jumping.",
         .options = {"Relative", "Absolute", "Off"},
         .symbol = "display-line-numbers-type", .values = {"'relative", "t", "nil"}},
        {.id = Setting::hl_line, .tab = "Editor", .group = "LINES", .title = "Highlight current line",
         .summary = "Shade the line the cursor is on.",
         .symbol = "global-hl-line-mode", .values = {"nil", "t"}, .aliases = {"hl-line-mode"}, .fallback = 1},
        {.id = Setting::indent_guides, .tab = "Editor", .group = "LINES", .title = "Indent guides",
         .summary = "Thin lines that show how code is nested.",
         .symbol = "eemacs-indent-guides", .values = {"nil", "t"}, .aliases = {"indent-bars-mode"},
         .tui = false, .fallback = 1},
        {.id = Setting::trailing_ws, .tab = "Editor", .group = "LINES", .title = "Show trailing spaces",
         .summary = "Mark spaces left at the end of a line.",
         .symbol = "show-trailing-whitespace", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::fill_column, .tab = "Editor", .group = "LINE LENGTH", .title = "Line length guide",
         .summary = "A faint rule where lines get too long.",
         .symbol = "global-display-fill-column-indicator-mode", .values = {"nil", "t"},
         .aliases = {"display-fill-column-indicator-mode"}, .fallback = 1},
        {.id = Setting::fill_width, .tab = "Editor", .group = "LINE LENGTH", .title = "Guide column",
         .summary = "Where the guide sits.",
         .options = {"72", "80", "100", "120"},
         .symbol = "fill-column", .values = {"72", "80", "100", "120"}, .fallback = 1},
        {.id = Setting::sideline, .tab = "Editor", .group = "PROBLEMS", .title = "Inline problems",
         .summary = "Show errors and warnings at the end of their line.",
         .symbol = "eemacs-inline-problems", .values = {"nil", "t"}, .aliases = {"flymake-sideline-mode"},
         .fallback = 1},
        {.id = Setting::hover_cards, .tab = "Editor", .group = "PROBLEMS", .title = "Hover cards",
         .summary = "Rest the pointer on a word or a change mark to see what it is.",
         .options = {"Off", "Quick", "Normal", "Slow"},
         .symbol = "eldoc-idle-delay", .values = {"nil", "0.2", "0.45", "1.0"}, .fallback = 2},

        // ── Window ──────────────────────────────────────────────────────────
        {.id = Setting::menu_bar, .tab = "Window", .group = "BARS", .title = "Menu bar",
         .summary = "File, Edit, View\u2026 and the command search along the top.",
         .symbol = "menu-bar-mode", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::workspace_tabs, .tab = "Window", .group = "BARS", .title = "Workspace tabs",
         .summary = "A row of tabs that each keep their own split of panes.",
         .options = {"Automatic", "Always", "Never"},
         .symbol = "tab-bar-show", .values = {"1", "t", "nil"}, .aliases = {"tab-bar-mode"}},
        {.id = Setting::status_bar, .tab = "Window", .group = "BARS", .title = "Status bar",
         .summary = "One bar at the bottom for the whole window, or an Emacs mode line under each pane. Automatic: mode lines in Emacs Mode.",
         .options = {"Automatic", "Status bar", "Mode lines"},
         .symbol = "eemacs-status-bar", .values = {"'auto", "'frame", "'mode-line"}},
        {.id = Setting::scroll_bar, .tab = "Window", .group = "PANES", .title = "Overview scroll bar",
         .summary = "A scroll bar that marks problems, changes and matches.",
         .symbol = "scroll-bar-mode", .values = {"nil", "'right"}, .fallback = 1},
        {.id = Setting::file_tabs, .tab = "Window", .group = "PANES", .title = "File tabs",
         .summary = "Open files as tabs above each pane.",
         .symbol = "global-tab-line-mode", .values = {"nil", "t"}, .aliases = {"tab-line-mode"}, .fallback = 1},
        {.id = Setting::breadcrumbs, .tab = "Window", .group = "PANES", .title = "Breadcrumbs",
         .summary = "Folder \u203A file \u203A function above the code.",
         .symbol = "eemacs-breadcrumbs", .values = {"nil", "t"}, .aliases = {"breadcrumb-mode"}, .fallback = 1},
        {.id = Setting::project_panel, .tab = "Window", .group = "PROJECT PANEL", .title = "Project panel",
         .summary = "Your project's files on the left.",
         .symbol = "eemacs-project-panel", .values = {"nil", "t"}, .fallback = 1},
        {.id = Setting::panel_width, .tab = "Window", .group = "PROJECT PANEL", .title = "Panel width",
         .summary = "How much room the project panel takes.",
         .options = {"Narrow", "Medium", "Wide"},
         .symbol = "eemacs-project-panel-width", .values = {"'narrow", "'medium", "'wide"}, .fallback = 1},

        // ── Keyboard ────────────────────────────────────────────────────────
        {.id = Setting::emacs_mode, .tab = "Keyboard", .group = "KEYS", .title = "Emacs Mode",
         .summary = "Lisp command names, C-x key notation, *scratch* and init.el. Every Emacs key works either way.",
         .symbol = "eemacs-profile", .values = {"'beginner", "'emacs"}},
        {.id = Setting::which_key, .tab = "Keyboard", .group = "KEYS", .title = "Key hints",
         .summary = "After a prefix like Ctrl+X, a popup lists the keys that can follow.",
         .symbol = "which-key-mode", .values = {"nil", "t"}, .fallback = 1},
    };
    return t;
}

constexpr std::string_view kTabs[] = {"Appearance", "Editor", "Window", "Keyboard"};
constexpr std::string_view kTabSummaries[] = {
    "Theme, text, cursor and the shape of things.",
    "How code is drawn and what it tells you.",
    "The bars, panes and panel around your code.",
    "Shortcuts and how keys are written.",
};

[[nodiscard]] std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

} // namespace

std::span<const SettingInfo> settings() noexcept { return table(); }

bool offered_on(const SettingInfo& s, Frontend f) noexcept { return f == Frontend::gui ? s.gui : s.tui; }

std::vector<Setting> offered_settings(Frontend f) {
    std::vector<Setting> out;
    for (const auto& s : table())
        if (offered_on(s, f)) out.push_back(s.id);
    return out;
}

std::span<const std::string_view> setting_tabs() noexcept { return kTabs; }

std::string_view setting_tab_summary(std::size_t tab) noexcept {
    return tab < std::size(kTabSummaries) ? kTabSummaries[tab] : std::string_view{};
}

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
    // a number between the options (init.el's (setq fill-column 90)): the nearest one
    char* end = nullptr;
    const std::string str(lisp);
    const double n = std::strtod(str.c_str(), &end);
    if (end && *end == '\0' && end != str.c_str()) {
        std::optional<int> best;
        double gap = 0;
        for (std::size_t k = 0; k < i.values.size(); ++k) {
            const std::string vs(i.values[k]);
            char* ve = nullptr;
            const double v = std::strtod(vs.c_str(), &ve);
            if (!ve || *ve != '\0' || ve == vs.c_str()) continue;
            if (!best || std::abs(v - n) < gap) { best = static_cast<int>(k); gap = std::abs(v - n); }
        }
        return best;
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
