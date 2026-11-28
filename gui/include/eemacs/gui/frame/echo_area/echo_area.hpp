#pragma once
// Frame › EchoArea
//
// The bottom line of the frame is a sum type, because it IS one: idle,
// showing a message, or hosting the minibuffer — with vertico completions
// under the prompt, the echo area growing upward.
//
//     EchoState ::= Idle | Message{severity, text} | Prompt{Minibuffer, Completions?}
//
// The right edge echoes the pending key sequence ("C-x-") as key caps.

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "../../core/look.hpp"
#include "../../core/widget.hpp"
#include "completions/completions.hpp"
#include "minibuffer/minibuffer.hpp"

namespace eemacs::gui {

namespace echo {
enum class Severity : std::uint8_t { info, hint, success, warning, error };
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

struct EchoArea {
    Look        look{};
    EchoState   state = echo::Idle{};
    std::string keys;   // pending prefix, e.g. "C-x"

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
