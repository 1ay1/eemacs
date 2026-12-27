#pragma once
// controls › Wash
//
// A patch of colour laid at a place in its parent: the current line's band,
// a match's highlight behind its word, an indent guide, the rule at the fill
// column, a veil over code nothing uses. It takes no clicks: what is under
// it is what the pointer is on.

#include <optional>

#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Wash {
    using Ink = mayag::Color<mayag::Srgb>;   ///< a face (it follows the theme) or a colour of Lisp's

    mayag::Vec2        at{};            ///< its corner, in its parent
    mayag::Vec2        size{};
    Ink                ink{face::hl_line};
    float              radius = 0;      ///< as the Corners setting shapes it
    std::optional<Ink> edge{};          ///< a line around it (the match the search is on)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
