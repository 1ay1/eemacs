#pragma once
// controls › MatchedText
//
// A name with the letters a search matched set apart (accented and bold):
// a file in the project panel's filter, a command in the palette, a
// completion, the argument a signature is at.

#include <string_view>
#include <vector>

#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

struct MatchedText {
    std::string_view        text;                 ///< must outlive the call to view()
    const std::vector<int>* matches = nullptr;    ///< the code points that matched (null: none)
    float                   size = 13;
    mayag::var::Token       base = face::fg_default;
    mayag::var::Token       hit = face::fg_accent;
    bool                    mono = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
