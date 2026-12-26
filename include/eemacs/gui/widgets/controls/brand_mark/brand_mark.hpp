#pragma once
// controls › BrandMark, IconTile
//
//   BrandMark   the editor's mark: an "e" on the accent's gradient
//   IconTile    an icon on a square washed with its own colour: what leads
//               a card (the start page's actions, a page's header)

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct BrandMark {
    float size = 52;
    bool  lifted = false;   ///< on a soft shadow (the start page's)

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct IconTile {
    mayag::dsl::Icon  icon = mayag::dsl::Icon::command;
    float             size = 34;
    float             glyph = 16;
    float             radius = 9;
    mayag::var::Token ink = face::fg_accent;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
