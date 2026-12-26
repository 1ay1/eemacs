#pragma once
// eemacs::tui — the theme registry (`load-theme`).
//
// A theme is a maya::Theme: 23 named colour slots. Faces (face.hpp) only
// ever name slots, so swapping the live theme with maya::app_set_theme()
// repaints everything on the next frame — no widget re-derives anything.
//
// The themes are core's catalogue (core/themes.hpp), the same names the GUI
// offers, each made into slots here; and the terminal's own palette.

#include <span>
#include <string_view>
#include <vector>

#include <maya/style/schemes.hpp>
#include <maya/style/theme.hpp>

#include <eemacs/core/engine_view.hpp>
#include <eemacs/core/themes.hpp>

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
        // syntax: each from the slot it has always been drawn in
        t.syn_keyword = t.accent;   t.syn_type = t.info;         t.syn_function = t.primary;
        t.syn_string = t.success;   t.syn_number = t.warning;    t.syn_constant = t.warning;
        t.syn_comment = t.muted;    t.syn_operator = t.link;     t.syn_punctuation = t.muted;
    });
static_assert(eemacs_mocha.complete(), "house theme must state every slot");

/// The terminal's own palette, operators in its link colour (not its red).
inline constexpr maya::Theme native = maya::Theme::derive(
    maya::theme::native, [](maya::Theme& t) { t.syn_operator = t.link; });

struct Entry {
    std::string_view   name;
    const maya::Theme* theme;
};

/// A catalogue theme as slots: its surfaces and hues where the faces look
/// for them (surface: hl-line, shadow: bars, overlay: popups, selection:
/// the region).
[[nodiscard]] maya::Theme of_spec(const eemacs::core::ThemeSpec& s);

/// Any theme Lisp loaded, from its realized faces (a package's, Emacs's
/// own): its `default' pair and the faces that say what its hues are.
[[nodiscard]] maya::Theme of_faces(const eemacs::core::FaceSet& faces, const maya::Theme& fallback);

/// Every theme: the catalogue's (dark, then light), then the terminal's own.
[[nodiscard]] std::span<const Entry> all() noexcept;

[[nodiscard]] constexpr const maya::Theme& fallback() noexcept { return eemacs_mocha; }

/// By name, or by one it used to have.
[[nodiscard]] const Entry* find(std::string_view name) noexcept;

} // namespace eemacs::tui::themes
