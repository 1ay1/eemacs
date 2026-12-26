#pragma once
// Frame › WindowTree › Window › Page › ThemeGrid, ThemeButton, ThemeMenu
//
// Choosing a theme out of some six hundred:
//
//     ThemeButton   the theme in use, as a dropdown ("Mocha ▾") at the row's right
//     ThemeMenu     what it opens (a popup under it): a search box that has the
//                   keys, All / Dark / Light, and a list of every theme that is
//                   left, each with its colours beside its name
//     ThemeGrid     under the row, a few favourites as tiles: one click each
//
// The pointer on a theme (a row of the menu, a tile) tries it on the whole
// window; a click keeps it. In the menu the arrows try them on one after
// another, Enter keeps one, Escape closes.
//
// A theme is `PageSetting{window, index, theme}` wherever it is shown; the
// rest are the options below.

#include <cstdint>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct ThemeGrid {
    Look                     look{};
    WindowId                 window{};
    std::uint8_t             index = 0;        ///< the setting's PageSetting::index
    std::vector<int>         ids;              ///< the tiles: a theme's place each (themes::at)
    std::vector<std::string> names;            ///< ... and what each is called
    int                      chosen = -1;      ///< the theme in use (its place)
    int                      trying = -1;      ///< the one being tried on, -1: none
    bool                     locked = false;   ///< init.el chose: shown, not clickable
    bool                     menu_open = false;   ///< the dropdown's list is open: its rows are the ones tipped
    float                    width = 628;

    /// PageSetting::option for what isn't a theme.
    static constexpr std::uint16_t kDropdown = 0xFFFF;   ///< the button: opens and closes the menu
    static constexpr std::uint16_t kSearch   = 0xFFFE;   ///< the menu's search box
    static constexpr std::uint16_t kAll      = 0xFFFD;   ///< All / Dark / Light
    static constexpr std::uint16_t kDark     = 0xFFFC;
    static constexpr std::uint16_t kLight    = 0xFFFB;
    static constexpr std::uint16_t kGround   = 0xFFF9;   ///< between themes: nothing to press (what is tried on stays)
    static constexpr std::uint16_t kFirstOption = kGround;

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// One tile of the grid: a window in theme `t`'s colours, its name under it.
struct ThemeTile {
    Look              look{};
    const EmacsTheme* theme = nullptr;
    std::string       name;
    bool              chosen = false;
    bool              trying = false;   ///< the pointer is on it: the window wears it

    static constexpr float kWidth = 116, kHeight = 66;

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// A theme's colours in a few pixels: its ground, three of its inks, its accent.
struct ThemeSwatch {
    const EmacsTheme* theme = nullptr;
    float             width = 34, height = 20;

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// The dropdown's button: the theme in use.
struct ThemeButton {
    Look              look{};
    WindowId          window{};
    std::uint8_t      index = 0;
    const EmacsTheme* theme = nullptr;
    std::string       name;
    bool              open = false;
    bool              locked = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// What the button opens: every theme, to search and to try on.
struct ThemeMenu {
    Look                     look{};
    WindowId                 window{};
    std::uint8_t             index = 0;
    std::string              query;          ///< typed into its search box
    int                      mode = 0;       ///< 0 all, 1 dark, 2 light
    int                      total = 0;      ///< every theme there is
    int                      matches = 0;    ///< ... that the search and the mode leave
    int                      offset = 0;     ///< the first of them in sight
    std::vector<int>         ids;            ///< the ones in sight: a theme's place each
    std::vector<std::string> names;          ///< ... what each is called
    std::vector<std::string> notes;          ///< ... and what it is ("Dark", "Light, a terminal scheme")
    int                      chosen = -1;    ///< the theme in use
    int                      trying = -1;    ///< the one being tried on

    static constexpr int   kRows = 10;       ///< themes in sight at once
    static constexpr float kWidth = 340, kRow = 30;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
