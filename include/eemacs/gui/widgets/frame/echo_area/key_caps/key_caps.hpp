#pragma once
// Frame › EchoArea › KeyCaps
//
// The keys pressed so far of a chord that waits for more ("C-x" → [C-x] …),
// as key caps at the right of the bottom bar.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct KeyCaps {
    Look        look{};
    std::string keys;   ///< space-separated, "" for none

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
