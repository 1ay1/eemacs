#pragma once
// controls › KeyChord
//
// A shortcut as the keys one presses: "Ctrl+K, Ctrl+L" is four small caps,
// the two presses a little apart. Emacs's own notation ("C-x 3") is a cap a
// key. Shown at the end of a palette's row and in the menu bar's search box.

#include <string>
#include <string_view>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct KeyChord {
    Look        look{};
    std::string keys;
    bool        lit = false;   ///< on the chosen row: a step brighter

    /// The presses, each the caps it holds: "Ctrl+K, F9" → {{Ctrl, K}, {F9}}.
    [[nodiscard]] static std::vector<std::vector<std::string>> presses(std::string_view keys);
    /// How wide it is drawn, for a row that shares its room out.
    [[nodiscard]] float width(const Ctx& c) const;
    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
