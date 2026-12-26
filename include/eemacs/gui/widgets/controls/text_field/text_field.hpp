#pragma once
// controls › InputLine, TextField
//
//   InputLine   a line of typed text as the window draws it: the text (or a
//               hint while empty), the caret where typing lands, and what is
//               selected. No frame: a palette's big field, a find bar's small
//               one and a page's search box all hold one.
//   TextField   an InputLine in a frame, with an icon before it and a count
//               after it: the project panel's filter, a page's search box.
//
// The text is the app's (Lisp's minibuffer, the model's query); these only draw it.

#include <optional>
#include <string>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct InputLine {
    Look              look{};
    std::string       text;
    std::string       placeholder;
    int               cursor = -1;      ///< the caret's column (-1: after the text)
    int               mark = -1;        ///< the other end of the selection (-1: none)
    bool              focused = true;   ///< keys go to it: the caret shows
    float             size = 0;         ///< 0: the look's ui size
    float             height = 0;       ///< 0: from the size
    mayag::var::Token ink = face::fg_default;

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct TextField {
    Look                            look{};
    std::string                     text;
    std::string                     placeholder;
    bool                            focused = true;
    std::optional<mayag::dsl::Icon> icon = mayag::dsl::Icon::search;
    std::string                     count;      ///< at its right end: "2 files"
    std::optional<Target>           target;     ///< a click on it
    float                           height = 0; ///< 0: the look's control height
    float                           size = 0;   ///< 0: the look's ui size
    float                           width = 0;  ///< 0: as wide as its room
    float                           radius = 6;
    std::string                     label;      ///< for assistive tools ("" = the placeholder)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
