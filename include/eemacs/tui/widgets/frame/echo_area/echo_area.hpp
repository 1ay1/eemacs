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
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <eemacs/core/engine_view.hpp>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>
#include <eemacs/tui/widgets/frame/echo_area/completions/completions.hpp>
#include <eemacs/tui/widgets/frame/echo_area/minibuffer/minibuffer.hpp>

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
/// The minibuffer as a Lisp completion UI composed it (vertico, icomplete):
/// its lines with Lisp's faces, and the cursor.
struct Lines {
    std::vector<eemacs::core::FormatLine>        lines;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    int                                          cursor_line = 0, cursor_col = 0;
};
} // namespace echo

using EchoState = std::variant<echo::Idle, echo::Message, echo::Prompt, echo::Lines>;

/// The selected pane's status at the right of the echo row: one status bar
/// for the frame instead of a mode line per window (beginners). Its chips are
/// `ModeLineSeg{window, seg}` targets, so a click does what the mode line's would.
struct FrameStatus {
    WindowId   window{};
    BufferInfo buffer{};
    Pos        point{};
};

struct EchoArea : widget {
    EchoState   state = echo::Idle{};
    std::string keys;          // pending prefix keys, e.g. "C-x-"
    std::optional<FrameStatus> status;
    std::string host;          // the server the project is on ("": this computer), at the left
    bool        host_up = true;
    Interaction ix{};

    [[nodiscard]] Element view() const;
    [[nodiscard]] int height() const noexcept;
};

} // namespace eemacs::tui
