#pragma once
// Frame › WindowTree › Window
//
// One Emacs window: TabLine? · HeaderLine? · TextArea · ModeLine.
// A Window is data about a buffer shown somewhere; it DERIVES its children's
// props from that data, so the chrome cannot disagree with the text.

#include <optional>
#include <string>
#include <vector>

#include "../../../core/look.hpp"
#include "../../../core/widget.hpp"
#include "header_line/header_line.hpp"
#include "mode_line/format_line.hpp"
#include "mode_line/mode_line.hpp"
#include "page/page.hpp"
#include "tab_line/tab_line.hpp"
#include "text_area/text_area.hpp"

namespace eemacs::gui {

struct Window {
    WindowId    id{};
    int         number = 1;
    bool        selected = false;
    BufferInfo  buffer{};
    Viewport    vp{};
    Display     display{};
    std::optional<std::vector<TabLine::Tab>> tabs;   // tab-line-mode
    int         current_tab = 0;
    bool        header_line = true;
    bool        mode_line = true;   // off: the frame's status bar speaks for this pane
    /// Lisp's own mode line / header line (customized formats): drawn
    /// instead of the native bar / crumbs, with the faces Lisp put on them.
    std::optional<eemacs::core::FormatLine>      lisp_mode_line, lisp_header_line, lisp_tab_line;
    /// The buffer's own `display-line-numbers' (set locally by its Lisp):
    /// drawn instead of display.numbers, which stays the frontend's setting.
    std::optional<LineNumbers> lisp_numbers;
    /// It shows an app drawn in text (special-mode: dashboard, magit, help):
    /// drawn without the editing chrome, unless its Lisp asks for numbers.
    bool app_buffer = false;
    /// Its buffer's Lisp turned `show-trailing-whitespace' off.
    bool no_trailing = false;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    std::optional<std::string> recording;
    /// A rendered page (the start page) shown instead of the text; it
    /// scrolls with `vp.scroll`, and the header line is skipped.
    std::optional<Page> page;

    [[nodiscard]] Node view(const Ctx& c, const Look& l) const;
};

} // namespace eemacs::gui
