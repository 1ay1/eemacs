#pragma once
// Frame › EchoArea
//
// The bottom line of the frame is a sum type, because it IS one: idle,
// showing a message, or hosting the minibuffer — with vertico completions
// under the prompt, the echo area growing upward.
//
//     EchoState ::= Idle | Message{severity, text} | Prompt{Minibuffer, Completions?}
//
// Idle or with a message it is also the frame's bottom bar:
//
//     EchoArea
//     ├── Dock?        the panel switches, at the left
//     ├── (message)
//     ├── KeyCaps      the pending key sequence ("C-x") as key caps
//     └── Status?      the selected pane's status, at the right

#include <cstdint>
#include <memory>
#include <optional>

#include <eemacs/core/engine_view.hpp>
#include <string>
#include <variant>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>
#include <eemacs/gui/widgets/frame/echo_area/completions/completions.hpp>
#include <eemacs/gui/widgets/frame/echo_area/minibuffer/minibuffer.hpp>
#include <eemacs/gui/widgets/frame/echo_area/status/status.hpp>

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

struct EchoArea {
    Look        look{};
    EchoState   state = echo::Idle{};
    std::string keys;   // pending prefix, e.g. "C-x"
    std::optional<FrameStatus> status;
    /// The dock's buttons at the left (Zed's), and which panel is open: 0 none,
    /// 1 files, 2 git, 3 outline, 4 the debugger. nullopt: no buttons.
    std::optional<int> dock;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
