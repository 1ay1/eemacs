#pragma once
// Frame › WindowTree › Window
//
// One Emacs window: TabLine? · HeaderLine? · TextArea · ModeLine.
// A Window is data about a buffer shown somewhere; it DERIVES its
// children's props from that data, so the chrome can never disagree with
// the text (the mode line's position is the text area's point, ...).

#include <memory>
#include <optional>
#include <vector>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/document/document.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/header_line/header_line.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/page/page.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/media/media.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/picture/picture.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/tab_line/tab_line.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/table/table.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/text_area/text_area.hpp>

namespace eemacs::tui {

struct Window : widget {
    WindowId    id{};
    int         number = 1;          // winum badge
    bool        selected = false;
    bool        keys = true;         // the keys go to its text when it is selected (not to a prompt over it)
    BufferInfo  buffer{};
    Viewport    vp{};
    Display     display{};
    std::optional<std::vector<TabLine::Tab>> tabs;   // tab-line-mode
    eemacs::core::BufferView::Offer preview_offer{};   // the button beside them
    int         current_tab = 0;
    bool        header_line = true;  // breadcrumb header
    bool        mode_line = true;    // off: the frame's status bar speaks for this window
    std::optional<std::string> recording;
    std::optional<Page> page;          // a rendered page (start page) instead of the text
    std::shared_ptr<TableState> table;   // its text shown as rows and columns
    std::shared_ptr<PictureState> picture;   // its file is a picture, shown as one
    std::shared_ptr<MediaState> media;   // its file is a film or a song, played
    std::shared_ptr<DocState> document;   // its text is Markdown shown as a document (null: it isn't)
    // From Lisp (core::plan_window): its own mode/header/tab lines when
    // customized (none: no line), a buffer's own numbers and cursor shape,
    // an app buffer (no editing chrome), a bare utility window.
    std::optional<eemacs::core::FormatLine>      lisp_mode_line, lisp_header_line, lisp_tab_line;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    std::optional<LineNumbers>                   lisp_numbers;
    bool                                         app_buffer = false;
    bool                                         utility = false;
    bool                                         no_trailing = false;
    std::optional<Display::Caret>                caret;
    Interaction ix{};

    [[nodiscard]] Element view() const;
};

} // namespace eemacs::tui
