#pragma once
// frame › window_tree › window › text_area › gutter › LispMark
//
// One mark Lisp put beside a line: margin text in its face, or a fringe
// bitmap by its name (Emacs's standard ones: bars and rectangles as a bar,
// exclamation and question marks as the glyph, arrows as a chevron, anything
// else a small square). In the gutter's marker column, or at the text's
// right edge for right-side ones.

#include <eemacs/core/display.hpp>
#include <eemacs/core/engine_view.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct LispMark {
    Look                               look{};
    const eemacs::core::WindowView::Mark* mark = nullptr;   ///< must outlive the call to view()
    const eemacs::core::FaceSet*       faces = nullptr;
    mayag::Vec2                        at{};       ///< its corner, in its parent
    float                              width = 14, height = 0;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
