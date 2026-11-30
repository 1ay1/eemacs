#pragma once
// eemacs::core — the settings both frontends offer, named both ways.
//
// What a setting IS (its group, its plain title and description, its
// options, the line of Emacs Lisp it stands for) lives here. How to read and
// change it in a model is each frontend's business, and a frontend may skip
// settings its widgets don't draw (`supported`).

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

enum class Setting : std::uint8_t {
    theme, line_numbers, hl_line, indent_guides, fill_column, trailing_ws,
    sideline, scroll_bar, file_tabs, breadcrumbs, project_panel, emacs_mode,
};

struct SettingInfo {
    Setting                       id;
    std::string_view              group;     // "EDITOR"
    std::string_view              title;     // "Line numbers"
    std::string_view              summary;   // one plain sentence
    std::vector<std::string_view> options;   // empty: a switch (0 off / 1 on)
    bool                          themes = false;   // options are the frontend's theme names
};

[[nodiscard]] std::span<const SettingInfo> settings() noexcept;
[[nodiscard]] const SettingInfo& info(Setting s) noexcept;

/// The setting's name in the settings file: "line_numbers". Themes are
/// stored per frontend ("gui.theme" / "tui.theme": their theme lists differ).
[[nodiscard]] std::string_view setting_key(Setting s) noexcept;

/// The Emacs Lisp a value stands for: "(global-hl-line-mode 1)". Theme
/// settings need the chosen theme's name.
[[nodiscard]] std::string lisp_for(Setting s, int value, std::string_view theme_name = {});

/// What the echo area says after a change: "Line numbers: Absolute" for a
/// beginner, the Lisp for an Emacs user. Empty for theme / Emacs Mode (they
/// announce themselves).
[[nodiscard]] std::string setting_message(Setting s, int value, bool beginner);

} // namespace eemacs::core
