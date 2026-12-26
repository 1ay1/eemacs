#pragma once
// controls › Pill
//
// A worded button in a row: "Install", "Remove", "Use Theme". The primary
// one is tinted with the accent; sixty of them in a column stay quiet until
// the pointer is over one.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Pill {
    Look        look{};
    std::string text;
    bool        primary = false;
    Target      target;

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// A link in running text: "Edit →", "Turn on Emacs Mode →".
struct Link {
    Look        look{};
    std::string text;
    Target      target;
    std::string label;      ///< what assistive tools read ("" = the text)
    float       size = 0;   ///< 0: the look's ui size
    bool        small = false;   ///< tight padding, for a note under a setting

    [[nodiscard]] Node view(const Ctx& c) const;
};

/// A small heading over a group of rows: "START", "RECENT", "LINES".
struct SectionLabel {
    Look        look{};
    std::string text;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
