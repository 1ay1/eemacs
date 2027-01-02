#pragma once
// eemacs::core — the settings both frontends offer, named both ways.
//
// What a setting IS lives here: its group, its plain title and description,
// its options, and the Emacs variable behind it. The Settings page is a
// friendly face on Customize: values are saved as `(custom-set-variables …)`
// in custom.el, and the user's init.el (which loads after it) wins. How to
// read and change a setting in a model is each frontend's business, and a
// frontend may skip settings its widgets don't draw.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

enum class Setting : std::uint8_t {
    theme, line_numbers, hl_line, indent_guides, fill_column, trailing_ws,
    sideline, scroll_bar, file_tabs, breadcrumbs, project_panel, emacs_mode,
    // the window's chrome and behaviour
    menu_bar, workspace_tabs, status_bar, hover_cards, which_key, fill_width, panel_width,
    // the GUI's look (a terminal's font and cursor are the terminal's)
    ui_font_size, code_font_size, line_spacing, corners, shadows, animations, cursor_style, cursor_blink, soft_wrap, restore_session, typing_boost,
    // Lisp's alone (SettingInfo::lisp): the frontends keep the choice and tell it
    format_on_save, tidy_on_save, show_hidden, autosave, preview_tabs, native_dialogs, inline_hints, auto_complete, inline_blame,
    web_pictures,
    term_scrollback, term_height, term_copy_on_select, term_close_on_exit, term_notify,
    // more of the look, and how code is typed
    accent, code_font, panel_side, indent_size, indent_tabs, auto_pairs, vim_keys, match_brackets, auto_reload,
    // every part of the window's look is a choice (the GUI's)
    density, contrast, window_opacity, ui_font,
    command_search, dock_buttons, status_problems, status_position, status_branch, status_language,
    tab_icons, tab_close, tree_icons, tree_indent, tree_git, palette_position, backdrop, change_bars,
    term_text_size,
    // how text itself is drawn
    ligatures, text_smoothing, text_weight,
    selection_whitespace, sticky_scroll, minimap, fade_unused,
    // (Lisp's too: its syntax tables say how deep a line starts)
    bracket_colors,
    // (Lisp's: a language's server is fetched when its first file opens)
    fetch_servers,
};

/// Themes are per frontend (their theme lists differ), so the theme setting
/// has one variable each.
enum class Frontend : std::uint8_t { gui, tui };

struct SettingInfo {
    Setting                       id;
    std::string_view              tab;       // the Settings page tab: "Appearance"
    std::string_view              group;     // a heading within it: "LINES"
    std::string_view              title;     // "Line numbers"
    std::string_view              summary;   // one plain sentence
    std::vector<std::string_view> options;   // empty: a switch (0 off / 1 on)
    bool                          themes = false;   // options are the frontend's theme names
    /// The Emacs variable: "display-line-numbers-type". Empty for the theme
    /// (see setting_symbol).
    std::string_view              symbol;
    /// The Lisp value for each option / for off and on: {"'relative", "t", "nil"}.
    std::vector<std::string_view> values;
    /// Other names init.el may use for it: "tab-line-mode", "load-theme".
    std::vector<std::string_view> aliases;
    /// The frontends that offer it.
    bool                          gui = true, tui = true;
    /// The value before anything sets it, when the frontend has no model to
    /// ask yet (tests, docs).
    int                           fallback = 0;
    /// The choice is Lisp's alone to act on: a frontend keeps the value and
    /// says `(eemacs--setting 'SYMBOL VALUE)`; nothing of its own changes.
    bool                          lisp = false;
};

/// Every setting, in Settings page order (tab, then heading, then row).
[[nodiscard]] std::span<const SettingInfo> settings() noexcept;
[[nodiscard]] const SettingInfo& info(Setting s) noexcept;
/// Does frontend `f` offer `s`?
[[nodiscard]] bool offered_on(const SettingInfo& s, Frontend f) noexcept;
/// The settings `f` offers, in page order: the index is PageSetting::index.
[[nodiscard]] std::vector<Setting> offered_settings(Frontend f);
/// The Settings page's tabs, in order.
[[nodiscard]] std::span<const std::string_view> setting_tabs() noexcept;
/// One line under each tab's name: what lives there.
[[nodiscard]] std::string_view setting_tab_summary(std::size_t tab) noexcept;

/// The Emacs variable a setting is saved as. The theme is
/// `eemacs-gui-theme` / `eemacs-tui-theme`.
[[nodiscard]] std::string_view setting_symbol(Setting s, Frontend f) noexcept;
/// A value as Lisp: line numbers 1 → "t", a switch 0 → "nil", a theme → "'nord".
[[nodiscard]] std::string setting_value(Setting s, int value, std::string_view theme_name = {});
/// Lisp back to a value; a switch also takes a minor-mode argument (1 / -1 /
/// 0), the way `(global-hl-line-mode -1)` reads. Not for the theme (names
/// are the frontend's): use lisp_unquote.
[[nodiscard]] std::optional<int> setting_parse(Setting s, std::string_view lisp);
/// "'nord" → "nord"; "\"nord\"" → "nord".
[[nodiscard]] std::string lisp_unquote(std::string_view lisp);

/// The line of Emacs Lisp a value stands for, as one would write it in
/// init.el: "(setopt global-hl-line-mode t)", "(load-theme 'nord t)".
[[nodiscard]] std::string lisp_for(Setting s, int value, std::string_view theme_name = {});

/// What the echo area says after a change: "Line numbers: Absolute" for a
/// beginner, the Lisp for an Emacs user. Empty for theme / Emacs Mode (they
/// announce themselves).
[[nodiscard]] std::string setting_message(Setting s, int value, bool beginner);

} // namespace eemacs::core
