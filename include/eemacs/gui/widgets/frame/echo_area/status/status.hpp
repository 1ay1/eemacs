#pragma once
// Frame › EchoArea › Status
//
// The selected pane's status, at the right of the bottom bar: one status bar
// for the whole frame (Zed / VS Code) instead of a mode line per pane —
// problems, line and column, the git branch, the language, unsaved.
// Segments are `ModeLineSeg{window, seg}` targets, so a click does what the
// same segment of a mode line does.

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>

namespace eemacs::gui {

struct FrameStatus {
    WindowId   window{};
    BufferInfo buffer{};
    Pos        point{};
    /// What is selected: its lines and characters (0: nothing), and how many
    /// cursors there are besides this one.
    int        sel_lines = 0, sel_chars = 0, more_cursors = 0;
    bool       page = false;   // a rendered page: no position / language
    std::string note;          // what else to say of it (a picture's size)
    /// Which segments the bar shows (Settings › Window › Status bar).
    bool       problems = true, position = true, branch = true, language = true;
};

struct Status {
    Look        look{};
    FrameStatus status{};
    float       room = 0;   ///< the width it may take (0: any); what doesn't fit is left out, least needed first

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
