#pragma once
// Frame › WindowTree › Window › Page › SettingRow
//
// One setting: its name and a plain line about it on the left, its control
// on the right — a Switch (no options), Choices (a few options; a dot each
// when they are colours), or a ThemeGrid below the text. A control too wide
// to sit beside the text goes on its own line. A setting init.el made is
// shown dimmed, with where it was set and a link there.
//
// Targets: `PageSetting{window, index, option}`; a switch row is one button.

#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/theme_grid/theme_grid.hpp>

namespace eemacs::gui {

struct SettingRow {
    struct Setting {
        std::string              title;
        std::string              summary;
        std::string              lisp;      // shown in mono under the summary (Emacs Mode), "" = none
        std::vector<std::string> options;   // empty: a switch
        int                      value = 0; // switch: 0/1; choice: option index
        bool                     themes = false;   // options are theme names: draw previews
        /// Themes: `options` name the favourite tiles under the row, `ids` say
        /// which theme each is (its place, also its PageSetting::option),
        /// `value` is the place of the one in use and `theme_name` what it is
        /// called; `theme_open`: its dropdown is; `theme_trying`: the one tried on.
        std::string              theme_name;
        bool                     theme_open = false;
        int                      theme_trying = -1;
        /// One per option: draw each as a dot of its colour (the accent), not a word.
        std::vector<Rgb>         colors;
        /// One per option: the value it stands for (PageSetting::option) where
        /// that isn't its position (only the installed fonts are listed).
        std::vector<int>         ids;
        /// init.el sets it: the control is shown dimmed and inert, with this
        /// note ("Set in init.el, line 14") and an "Edit" link
        /// (PageSetting{window, index, kEdit}: to that line).
        std::string              locked;
        int                      edit_action = 0;
        /// Its PageSetting::index (the page shows one tab's rows, so it's not
        /// the row's position); -1: its position.
        int                      index = -1;
        /// Meaningless right now (the guide column while the guide is off):
        /// drawn dimmed, still clickable.
        bool                     disabled = false;
    };
    /// PageSetting::option of a locked row's "Edit" link: to the line of init.el that sets it.
    static constexpr std::uint16_t kEdit = 0xFFF0;

    Look     look{};
    WindowId window{};
    Setting  setting{};
    int      index = 0;     ///< its PageSetting::index, resolved
    float    width = 660;   ///< the card's (the row pads itself inside it)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
