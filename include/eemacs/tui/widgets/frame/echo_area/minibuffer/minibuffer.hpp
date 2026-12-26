#pragma once
// Frame › EchoArea › Minibuffer
//
// The prompt line: `12/340 M-x ▏input▏ (default: foo)`. The count prefix
// is vertico-count; the input carries a real cursor cell; clicking the
// line is `target::Minibuffer` (local x → cursor column).

#include <optional>
#include <string>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>

namespace eemacs::tui {

struct Minibuffer : widget {
    std::string                prompt = "M-x ";
    std::string                input;
    int                        cursor = 0;   // code points into input
    std::optional<std::string> default_value;
    std::optional<std::string> count;        // "12/340"
    Interaction                ix{};

    [[nodiscard]] Element view() const;
    /// Width of everything left of the input (for click → cursor).
    [[nodiscard]] int input_offset() const noexcept;
};

} // namespace eemacs::tui
