#pragma once
// Frame › WindowTree › Window › TextArea › Sideline, LineNote
//
//   Sideline   a problem's message at the end of its line: a dot and the
//              words on a wash of the problem's colour (error-lens)
//   LineNote   a quiet note after the cursor line's text: who last changed it

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct Sideline {
    Look              look{};
    std::string       message;
    mayag::var::Token ink = face::fg_error;
    float             max_w = 400;

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct LineNote {
    Look        look{};
    std::string text;
    float       max_w = 400;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
