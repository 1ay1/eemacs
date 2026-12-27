#pragma once
// frame › echo_area › LispLinesView
//
// Lines a Lisp completion UI composed (vertico's minibuffer), faces kept,
// with a bar cursor at (cursor_line, cursor_col): in the echo area, in a
// window that shows the minibuffer, or in a child frame (vertico-posframe).

#include <vector>

#include <eemacs/core/display.hpp>
#include <eemacs/core/engine_view.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct LispLinesView {
    Look                                         look{};
    const std::vector<eemacs::core::FormatLine>* lines = nullptr;   ///< must outlive the call to view()
    const eemacs::core::FaceSet*                 faces = nullptr;
    int                                          cursor_line = 0, cursor_col = 0;
    float                                        pad_x = 12.0f;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
