#pragma once
// Frame › Popup › WhichKey
//
// which-key: after a prefix, its continuations in a grid filling the frame
// width, docked above the echo area. Each entry is a key cap, an arrow and
// a description; prefixes (`+tab`) are in the accent. A header names the
// prefix and the count. `target::WhichKeyEntry{i}` — clicking runs it.

#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct WhichKey {
    struct Binding {
        std::string key;
        std::string description;
        bool        prefix = false;
    };

    Look                 look{};
    std::string          prefix;     // "C-x"
    std::vector<Binding> bindings;
    float                dock_w = 0;  // the Frame sets it (docked full width)

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
