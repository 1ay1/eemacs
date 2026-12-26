#pragma once
// controls › Thumb, Backdrop
//
//   Thumb      where a list is in its rows: a slim bar beside a list that
//              shows some of many (candidates, completions)
//   Backdrop   the window behind a palette or a dialog: dimmed (or not: a
//              setting), the panel centred across it at the top or in the
//              middle. A click on it is `target`.

#include <optional>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Thumb {
    float track = 100;      ///< the list's height
    int   shown = 10;       ///< rows on screen
    int   total = 10;       ///< rows there are
    int   offset = 0;       ///< the first one on screen
    float width = 4;

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct Backdrop {
    Look                  look{};
    mayag::Vec2           window{};      ///< the window's size
    float                 top = 44;      ///< the panel's distance from the top (when not centred)
    bool                  centred = false;
    bool                  dim = true;
    std::optional<Target> target;

    [[nodiscard]] Node view(const Ctx& c, Node panel) const;
};

} // namespace eemacs::gui
