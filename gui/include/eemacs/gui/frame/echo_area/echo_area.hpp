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
#include <memory>
#include <optional>

#include <eemacs/core/engine_view.hpp>
#include <string>
#include <variant>

#include "../../core/look.hpp"
#include "../../core/widget.hpp"
#include "../window_tree/window/mode_line/mode_line.hpp"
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
    /// Another completion UI draws the minibuffer (vertico, icomplete, fido):
    /// its lines as composed in Lisp, faces kept; drawn instead of the above.
    std::vector<eemacs::core::FormatLine>        lisp_lines;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    int                                          cursor_line = 0, cursor_col = 0;
};
} // namespace echo

using EchoState = std::variant<echo::Idle, echo::Message, echo::Prompt>;

/// Lines a Lisp completion UI composed (vertico's minibuffer), faces kept,
/// with a bar cursor at (CURSOR_LINE, CURSOR_COL): in the echo area, or in a
/// child frame showing the minibuffer (vertico-posframe).
[[nodiscard]] Node lisp_lines_view(const Look& l, const std::vector<eemacs::core::FormatLine>& lines,
                                   const eemacs::core::FaceSet* faces, int cursor_line, int cursor_col,
                                   float pad_x = 12.0f);

/// The selected pane's status, shown at the right of the echo row: one
/// status bar for the whole frame (Zed / VS Code) instead of a mode line per
/// pane. Segments are `ModeLineSeg{window, seg}` targets, so a click does
/// what the same segment of a mode line does.
struct FrameStatus {
    WindowId   window{};
    BufferInfo buffer{};
    Pos        point{};
    bool       page = false;   // a rendered page: no position / language
};

struct EchoArea {
    Look        look{};
    EchoState   state = echo::Idle{};
    std::string keys;   // pending prefix, e.g. "C-x"
    std::optional<FrameStatus> status;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
