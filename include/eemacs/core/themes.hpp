#pragma once
// eemacs::core — the theme catalogue both frontends draw.
//
// A theme is its scheme's own colours, stated once: seven surfaces, three
// inks, ten hues, and the few places its syntax colouring departs from what
// each hue usually paints. The GUI derives every face from one (contrast
// checked), the terminal a maya::Theme, and both write the same names for
// `load-theme', so a theme picked in one frontend is the same in the other.

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace eemacs::core {

struct ThemeSpec {
    std::string_view name;    // `load-theme' name: "tokyo-night"
    std::string_view title;   // "Tokyo Night"
    bool             dark = true;
    /// Back to front: behind everything, the bars, the text area, hairlines,
    /// stronger lines, the brightest surface, popups.
    struct Surfaces { std::uint32_t crust, mantle, base, surface0, surface1, surface2, overlay; } bg;
    struct Inks { std::uint32_t text, subtext, muted; } ink;
    /// accent: the interface's (and keywords', unless Syntax says). blue:
    /// functions. sky: links, operators. teal: bracket matches. green:
    /// success, strings. yellow: warnings, types. peach: numbers, constants.
    /// red: errors, builtins. pink: preprocessor. lavender: properties.
    struct Hues { std::uint32_t accent, blue, sky, teal, green, yellow, peach, red, pink, lavender; } hue;
    /// Syntax where the scheme's differs from its hue's usual part (0: the usual).
    struct Syntax {
        std::uint32_t keyword = 0, function = 0, string = 0, type = 0, number = 0, op = 0, property = 0, builtin = 0,
                      comment = 0;
    } syn{};
};

/// Every theme: the ones drawn by hand (dark ones first, each family
/// together), then every terminal colour scheme by name (scheme_themes.cpp).
[[nodiscard]] std::span<const ThemeSpec> theme_specs() noexcept;
/// How many of them are drawn by hand: the first so many of theme_specs().
[[nodiscard]] std::size_t curated_theme_count() noexcept;
/// A number that changes when any theme's name or colours do.
[[nodiscard]] std::uint64_t theme_stamp() noexcept;
/// By name, or by a name it used to have ("tokyonight-night", "catppuccin-mocha").
[[nodiscard]] const ThemeSpec* theme_spec(std::string_view name) noexcept;

/// The spec as a GNU Emacs theme file (NAME-theme.el), from its colours as
/// they are: what a frontend with no face table of its own (the terminal)
/// puts on `custom-theme-load-path'.
[[nodiscard]] std::string theme_lisp(const ThemeSpec& t);
/// Write every spec's file into `dir` (only when the catalogue changed).
bool write_theme_files(const std::filesystem::path& dir);

} // namespace eemacs::core
