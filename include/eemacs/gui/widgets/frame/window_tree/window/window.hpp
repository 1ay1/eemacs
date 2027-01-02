#pragma once
// Frame › WindowTree › Window
//
// One Emacs window: TabLine? · HeaderLine? · TextArea · ModeLine.
// A Window is data about a buffer shown somewhere; it DERIVES its children's
// props from that data, so the chrome cannot disagree with the text.

#include <optional>
#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/app_bar/app_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/header_line/header_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/format_line/format_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/markdown/markdown.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/find_page/find_page.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/page.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/pages/pages.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/table/table.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/web_bar/web_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/web_view/web_view.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/tab_line/tab_line.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/terminal/terminal.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_area.hpp>

namespace eemacs::gui {

/// See Window::lisp_lines.
struct LispLines {
    std::vector<eemacs::core::FormatLine> lines;
    int                                   cursor_line = 0, cursor_col = 0;
};

struct Window {
    WindowId    id{};
    int         number = 1;
    bool        selected = false;
    BufferInfo  buffer{};
    Viewport    vp{};
    Display     display{};
    std::optional<std::vector<TabLine::Tab>> tabs;   // tab-line-mode
    int         current_tab = 0;
    int         lifted_tab = -1;   // the tab being dragged to another place (-1: none)
    std::optional<TabLine::Buttons> tab_buttons;   // back, forward, new, split beside the tabs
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
    /// A bare utility window (which-key, transient): core::WindowPlan::utility.
    bool utility = false;
    /// Its buffer's Lisp turned `show-trailing-whitespace' off.
    bool no_trailing = false;
    /// Its buffer's `cursor-type' when Lisp set one there (evil: a bar in
    /// insert state; nil: none); unset: the Settings cursor style.
    std::optional<Look::Caret> caret;
    /// Lines Lisp composed for this window instead of its text: the
    /// minibuffer shown in a child frame (vertico-posframe), candidates and all.
    std::optional<LispLines> lisp_lines;
    std::shared_ptr<const eemacs::core::FaceSet> faces;
    std::optional<std::string> recording;
    int more_cursors = 0;   // besides the one at point
    /// A rendered page (the start page) shown instead of the text; it
    /// scrolls with `vp.scroll`, and the header line is skipped.
    std::optional<Page> page;
    std::optional<FindPage> find_page;   // Find in Project, instead of the text
    std::optional<WebBar>   web;         // the browser's bar, over a web page (its text is the buffer's)
    std::vector<AppBar::Item> app_bar;   // the buttons over one of Emacs's own apps
    bool        panel = false;      // the terminal panel at the bottom, not a pane
    bool        markdown = false;   // its Markdown text shown as a document
    bool        picture = false;    // a picture's file, shown as one
    std::shared_ptr<TableState> table;   // its text shown as rows and columns
    std::shared_ptr<PagesState> pages;   // a PDF's
    std::shared_ptr<MediaState> media;   // a film's or a song's
    eemacs::core::BufferView::Offer preview_offer{};   // its file can be shown as something else: a button does
    /// A program's terminal drawn here instead of the buffer's text.
    std::optional<Terminal> terminal;
    /// A web page drawn here instead of the buffer's text.
    std::optional<WebView> web_view;

    /// Sizes and settings, as every widget has them; the frame fills it in.
    Look look{};

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
