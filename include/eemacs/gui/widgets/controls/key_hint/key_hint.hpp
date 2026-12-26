#pragma once
// controls › KeyHint
//
// A key cap and what it does, side by side: the "↑↓ move   ↵ run   esc close"
// line at the foot of a list.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct KeyHint {
    Look        look{};
    std::string keys;   ///< "esc", "↑↓"
    std::string does;   ///< "close"
    bool        mono = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
