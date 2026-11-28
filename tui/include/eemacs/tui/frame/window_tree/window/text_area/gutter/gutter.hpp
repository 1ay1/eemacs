#pragma once
// Frame › WindowTree › Window › TextArea › Gutter
//
// The left margin of a text area: a fringe column (diff/diagnostic/
// breakpoint marks) and line numbers (display-line-numbers-mode, absolute
// or relative). One cell of breathing room separates it from the text.
// Clicking it is `target::Gutter` (select line / toggle breakpoint).

#include <cstdint>
#include <vector>

#include "../../../../../core/widget.hpp"
#include "../../../../../input/interaction.hpp"

namespace eemacs::tui {

enum class LineNumbers : std::uint8_t { off, absolute, relative };

enum class FringeMark : std::uint8_t { added, modified, removed, error, warning, breakpoint };

struct FringeAt {
    int        line = 0;
    FringeMark mark = FringeMark::modified;
};

struct Gutter : widget {
    WindowId              window{};
    int                   first_line = 0;   // buffer line shown on row 0
    int                   rows = 0;
    int                   total_lines = 0;
    int                   current_line = 0;
    LineNumbers           numbers = LineNumbers::relative;
    std::vector<FringeAt> fringe;           // any order
    bool                  active = true;
    Interaction           ix{};

    /// Columns the gutter occupies (fringe + digits + gap).
    [[nodiscard]] int width() const noexcept;
    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
