#pragma once
// eemacs::tui — the theme registry (`load-theme`).
//
// A theme is a maya::Theme: 23 named colour slots. Faces (face.hpp) only
// ever name slots, so swapping the live theme with maya::app_set_theme()
// repaints everything on the next frame — no widget re-derives anything.
//
// eemacs ships its own default (Catppuccin Mocha with a Mauve accent) and a
// curated list of maya's built-in schemes; the full 400+ upstream schemes
// remain reachable through maya::theme::schemes.

#include <array>
#include <span>
#include <string_view>

#include <maya/style/schemes.hpp>
#include <maya/style/theme.hpp>

namespace eemacs::tui::themes {

/// eemacs's house theme: Catppuccin Mocha, accent pulled to Mauve, and
/// selection/highlight tuned so the region reads over hl-line.
inline constexpr maya::Theme eemacs_mocha = maya::Theme::derive(
    maya::theme::catppuccin_mocha, [](maya::Theme& t) {
        t.accent    = maya::Color::hex(0xCBA6F7);   // mauve
        t.primary   = maya::Color::hex(0x89B4FA);   // blue
        t.secondary = maya::Color::hex(0xF5C2E7);   // pink
        t.cursor    = maya::Color::hex(0xF5E0DC);   // rosewater
        t.surface   = maya::Color::hex(0x262637);   // hl-line: one step above base
        t.shadow    = maya::Color::hex(0x181825);   // mantle: bars, inactive chrome
        t.overlay   = maya::Color::hex(0x313244);   // surface0: popups
        t.selection = maya::Color::hex(0x45475A);   // surface1: region
        t.highlight = maya::Color::hex(0x3B3F5C);
        t.border    = maya::Color::hex(0x45475A);
        t.muted     = maya::Color::hex(0x7F849C);   // overlay1
        t.placeholder = maya::Color::hex(0x585B70);
    });
static_assert(eemacs_mocha.complete(), "house theme must state every slot");

struct Entry {
    std::string_view   name;
    const maya::Theme* theme;
};

inline constexpr std::array registry{
    Entry{"eemacs-mocha",         &eemacs_mocha},
    Entry{"catppuccin-mocha",     &maya::theme::catppuccin_mocha},
    Entry{"catppuccin-macchiato", &maya::theme::catppuccin_macchiato},
    Entry{"catppuccin-latte",     &maya::theme::catppuccin_latte},
    Entry{"modus-vivendi",        &maya::theme::modus_vivendi},
    Entry{"modus-operandi",       &maya::theme::modus_operandi},
    Entry{"tokyonight-night",     &maya::theme::tokyonight_night},
    Entry{"kanagawa-wave",        &maya::theme::kanagawa_wave},
    Entry{"gruvbox-dark",         &maya::theme::gruvbox_dark},
    Entry{"rose-pine",            &maya::theme::rose_pine},
    Entry{"nord",                 &maya::theme::nord},
    Entry{"dracula",              &maya::theme::dracula},
    Entry{"everforest-dark",      &maya::theme::everforest_dark_med},
    Entry{"github-dark",          &maya::theme::github_dark_default},
    Entry{"terminal (native)",    &maya::theme::native},
};

static_assert([] {
    for (const auto& e : registry)
        if (!e.theme->complete()) return false;
    return true;
}(), "every registered theme must be total");

[[nodiscard]] constexpr std::span<const Entry> all() noexcept { return registry; }

[[nodiscard]] constexpr const maya::Theme& fallback() noexcept { return eemacs_mocha; }

[[nodiscard]] constexpr const Entry* find(std::string_view name) noexcept {
    for (const auto& e : registry)
        if (e.name == name) return &e;
    return nullptr;
}

} // namespace eemacs::tui::themes
