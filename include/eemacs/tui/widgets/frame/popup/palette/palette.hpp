#pragma once
// Frame › Popup › Palette
//
// The command palette in a terminal, as the GUI has it: a rounded panel
// floating a few rows below the top, centred, over the frame. A search field
// (icon, input with the cursor, placeholder when empty, result count at the
// right), a rule, the grouped candidates (the same Completions the
// minibuffer shows), and a footer: a hint left, key hints right.
//
// Targets: `Palette{}` (the whole panel: a press outside it closes it), and
// on it `Minibuffer{}` (the field; local x - field_offset() = column),
// `Candidate{i}`.

#include <string>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/widgets/frame/echo_area/completions/completions.hpp>

namespace eemacs::tui {

struct Palette : widget {
    std::string input;
    int         cursor = 0;          // code points into input
    std::string placeholder;
    std::string count;               // "12 results"
    std::string hint;                // footer, left
    std::string keys_hint;           // footer, right
    Completions list{};
    int         width = 72;          // panel width (the frame clamps it to the screen)
    Interaction ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] Extent  extent() const noexcept;
    /// Columns from the field's left edge to the first input column.
    [[nodiscard]] static int field_offset() noexcept;
};

} // namespace eemacs::tui
