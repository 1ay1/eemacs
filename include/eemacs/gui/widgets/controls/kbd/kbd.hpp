#pragma once
// controls › Kbd
//
// A key cap: `Ctrl+S`, `C-x`, `esc`. One look wherever a shortcut is shown
// (menus, cards, the palette's footer, which-key), so a key reads as a key.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Kbd {
    Look              look{};
    std::string       keys;
    float             size = 0;       ///< 0: the look's small size
    bool              mono = true;    ///< in the code face (a chord); off for a word ("esc")
    bool              strong = false;
    mayag::var::Token ink = face::fg_dim;
    float             min_w = 0;      ///< > 0: at least this wide, the keys centred (a column of caps)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
