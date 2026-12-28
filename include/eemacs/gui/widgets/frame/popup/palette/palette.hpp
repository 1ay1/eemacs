#pragma once
// Frame › Popup › Palette
//
// The command palette, floating near the top of a dimmed frame: a big search
// field, the grouped candidates (the same Completions the minibuffer shows),
// and a footer: a hint or how many match, and what the keys do. With a
// `title` it is a question instead: what is asked, and a framed field for the
// answer ("Go to line") or the answers to choose from. The overlay
// is a window-wide transparent strip so the panel can centre itself
// without percentages (overlays are measured against the window); clicking
// the strip beside the panel closes it.
//
// Targets: `Minibuffer{}` (the field), `Candidate{i}`, `Backdrop{}` (the
// dimmed strip around the panel: a click there closes the palette).

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/echo_area/completions/completions.hpp>

namespace eemacs::gui {

struct Palette {
    Look        look{};
    std::string input;
    int         cursor = 0;                    // code points into input
    int         mark = -1;                     // the other end of a selection, -1: none
    std::string title;                         // a question, above the field ("Save as")
    bool        field = true;                  // false: only choose, nothing to type
    bool        small = false;                 // a question of a few words: a narrow box
    std::string placeholder = "Type a command";
    std::string count;                         // "3 of 41"
    std::string hint = "Search matches names, descriptions and Lisp symbols";   // footer, right
    std::string action = "run";                // what Enter does, in the footer: "run", "open"
    Completions list{};
    float       window_w = 0;                  // set by the Frame

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
