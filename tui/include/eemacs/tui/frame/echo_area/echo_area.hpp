#pragma once
// Frame › EchoArea
//
// The bottom line of the frame is a sum type, because it IS one: it is
// idle, or showing a message, or hosting the minibuffer — with vertico
// completions listed under the prompt, the echo area growing upward.
//
//     EchoState ::= Idle | Message{severity, text} | Prompt{Minibuffer, Completions?}
//
// The right edge echoes the pending key sequence ("C-x-"), like Emacs.

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "../../core/widget.hpp"
#include "../../input/interaction.hpp"
#include "completions/completions.hpp"
#include "minibuffer/minibuffer.hpp"

namespace eemacs::tui {

namespace echo {
enum class Severity : std::uint8_t { info, hint, warning, error };
struct Idle {};
struct Message {
    Severity    severity = Severity::info;
    std::string text;
};
struct Prompt {
    Minibuffer                 minibuffer;
    std::optional<Completions> completions;
};
} // namespace echo

using EchoState = std::variant<echo::Idle, echo::Message, echo::Prompt>;

struct EchoArea : widget {
    EchoState   state = echo::Idle{};
    std::string keys;          // pending prefix keys, e.g. "C-x-"
    Interaction ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] int height() const noexcept;
};

} // namespace eemacs::tui
