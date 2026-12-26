#pragma once
// Frame › Popup › WhichKey
//
// which-key: after a prefix, the available continuations in a grid that
// fills the frame width, bottom-anchored above the echo area. Prefix
// entries (that open more keys) are marked `+` in the group face.
// `target::WhichKeyEntry{i}` — clicking an entry runs it.

#include <string>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct WhichKey : widget {
    struct Binding {
        std::string key;
        std::string description;
        bool        prefix = false;
    };

    std::string          prefix;        // "C-x"
    std::vector<Binding> bindings;
    int                  width = 80;    // set by the Frame (bottom-anchored)
    Interaction          ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;

private:
    struct Grid { int cols = 1, rows = 0, cell = 0; };
    [[nodiscard]] Grid grid() const noexcept;
};

} // namespace eemacs::tui
