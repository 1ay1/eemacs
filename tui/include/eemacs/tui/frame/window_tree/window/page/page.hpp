#pragma once
// Frame › WindowTree › Window › Page
//
// A rendered page in place of a text area: the terminal start page. A small
// logo and title, one line of purpose, a START list of command rows (icon,
// name, what it does, its keys), RECENT files, and a footer link. The column
// centres itself in the window and every row is a typed target.
//
// Targets: `PageAction{window, i}` (the footer link is the last action),
// `PageRecent{window, i}`.

#include <optional>
#include <string>
#include <vector>

#include <maya/style/color.hpp>

#include "../../../../core/widget.hpp"
#include "../../../../input/interaction.hpp"

namespace eemacs::tui {

struct Page : widget {
    struct Action {
        std::string icon;      // a glyph
        std::string title;
        std::string summary;
        std::string keys;      // "Ctrl+X, p, f", "" for none
    };
    struct Recent {
        std::string name;
        std::string where;
    };
    /// A settings row: title + plain summary, then its control — a switch
    /// (no options), a segmented choice, or a theme list (swatches drawn from
    /// `swatches`, one colour row per option).
    struct Setting {
        std::string              title;
        std::string              summary;
        std::string              lisp;      // Emacs Mode: the Lisp it stands for
        std::vector<std::string> options;
        int                      value = 0;
        bool                     themes = false;
        std::vector<std::vector<maya::Color>> swatches;   // themes: a few colours per option
        std::string              locked;    // "Set in init.el, line 14": shown, control inert
        int                      index = -1;   // its PageSetting::index (-1: its position)
        bool                     disabled = false;   // meaningless right now: drawn dim, still clickable
    };
    struct Group {
        std::string          heading;
        std::vector<Setting> items;
    };

    WindowId            window{};
    std::string         title = "Welcome to eemacs";
    std::string         tagline;
    std::vector<Action> actions;
    std::vector<Recent> recent;
    std::vector<Group>  settings;     // flattened order = PageSetting::index
    /// Settings: a tab strip under the header (PageTab{window, i}); only the
    /// current tab's settings are in `settings`.
    std::vector<std::string> tabs;
    int                 tab = 0;
    std::string         tab_summary;
    std::string         badge;        // non-empty: a compact header with this glyph (Settings)
    std::string         footer;       // "Coming from Emacs?"
    std::string         footer_link;  // "Turn on Emacs Mode"
    bool                active = true;
    int                 top = 0;      // first line shown (the wheel scrolls tall pages)
    Interaction         ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
