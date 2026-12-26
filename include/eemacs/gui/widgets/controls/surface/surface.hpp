#pragma once
// controls › Card, Surface, PanelHeader
//
//   Card         a group of rows on a page: one quiet rounded box, a hairline
//                between rows (a Settings group, the list of extensions)
//   Surface      what floats above the window: a menu, a completion list, a
//                hint. Rounded, edged, lifted on the theme's shadow, and it
//                rises into place.
//   PanelHeader  the strip at the top of a side panel: its name in small
//                capitals, its tools at the right
//
// What each holds is given to view().

#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Card {
    float width = 660;
    bool  rules = true;   ///< a hairline between rows

    [[nodiscard]] Node view(const Ctx& c, std::vector<Node> rows) const;
};

struct Surface {
    Look              look{};
    float             pad = 5;
    float             gap = 0;
    float             min_w = 0, width = 0;
    float             radius = 0;      ///< 0: the look's large radius
    std::string       label;
    mayag::a11y::Role role = mayag::a11y::Role::group;

    [[nodiscard]] Node view(const Ctx& c, std::vector<Node> rows) const;
};

struct PanelHeader {
    Look        look{};
    std::string title;

    [[nodiscard]] Node view(const Ctx& c, std::vector<Node> tools = {}) const;
};

} // namespace eemacs::gui
