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

    WindowId            window{};
    std::string         title = "Welcome to eemacs";
    std::string         tagline;
    std::vector<Action> actions;
    std::vector<Recent> recent;
    std::string         footer;       // "Coming from Emacs?"
    std::string         footer_link;  // "Turn on Emacs Mode"
    bool                active = true;
    Interaction         ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
