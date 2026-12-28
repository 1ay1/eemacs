#pragma once
// controls › InputCaret
//
// The cursor of a text field, of any kind of field (a prompt's, the
// palette's, a find bar's, a page's search box): a block, a bar or an
// underline as Settings › Cursor says, blinking as Settings › Cursor blinks
// says, just as the one in a file does. A block shows the character it is on
// in the window's colour.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct InputCaret {
    Look        look{};
    mayag::Vec2 at{};             ///< the corner of the character it is on, in the field
    float       height = 0;       ///< the text's
    std::string under;            ///< the character it is on ("" past the last)
    float       size = 0;         ///< the text's size
    bool        mono = false;     ///< the text is in the code font

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
