#include <eemacs/gui/widgets/frame/window_tree/window/window.hpp>

#include <eemacs/gui/widgets/frame/echo_area/lisp_lines/lisp_lines.hpp>
#include <eemacs/gui/widgets/frame/echo_area/echo_area.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>

namespace eemacs::gui {

Node Window::view(const Ctx& c) const {
    const Look& l = look;
    using namespace mayag::dsl;
    using mayag::pct;
    // The window's width as layout measured it last frame: text viewport +
    // gutter + scroll bar (a page is its viewport alone). The chrome drops segments to fit it.
    const float gutter_w = Gutter{.look = l, .total_lines = vp.text->line_count(), .numbers = display.numbers}.px_width();
    const float avail = vp.scroll->viewport.x <= 0 ? c.size.x
                      : page || find_page || terminal || web_view || picture || table || pages || media ? vp.scroll->viewport.x
                             : vp.scroll->viewport.x + gutter_w + (display.scroll_bar ? ScrollBar::kWidth : 0.0f);
    std::vector<Node> rows;
    if (lisp_tab_line) {
        if (!lisp_tab_line->none)
            rows.push_back(FormatLineBar{.window = id, .look = l, .line = *lisp_tab_line, .faces = faces,
                                         .active = selected, .area = FormatLineBar::Area::tab_line}.view(c));
    } else if (tabs)
        rows.push_back(TabLine{.window = id, .look = l, .tabs = *tabs, .buttons = tab_buttons, .current = current_tab, .lifted = lifted_tab, .active = selected,
                               .avail = avail}
                           .view(c));
    if (web) {
        WebBar b = *web;
        b.window = id;
        b.look = l;
        rows.push_back(b.view(c));
    } else if (find_page) {   // (it has its own head)
    } else if (lisp_header_line && !page) {
        if (!lisp_header_line->none)
            rows.push_back(FormatLineBar{.window = id, .look = l, .line = *lisp_header_line, .faces = faces,
                                         .active = selected, .area = FormatLineBar::Area::header_line}.view(c));
    } else if (header_line && !page)
        rows.push_back(HeaderLine{
            .window = id, .look = l, .dirs = buffer.dirs, .file = l.plain ? std::string(FileTab::Tab{.name = buffer.name}.parts().first) : buffer.name,
            .symbol = buffer.which_function, .active = selected, .avail = avail,
        }.view(c));
    if (!app_bar.empty() && !page && !find_page && !terminal && !web)
        rows.push_back(AppBar{.window = id, .look = l, .items = app_bar, .avail = avail}.view(c));
    if (terminal) {
        Terminal t = *terminal;
        t.window = id;
        t.look = l;
        t.selected = selected;
        t.scroll = vp.scroll;
        t.clock = vp.caret_clock;
        rows.push_back(t.view(c));
    } else if (web_view) {
        WebView p = *web_view;
        p.window = id;
        p.look = l;
        p.selected = selected;
        p.scroll = vp.scroll;
        rows.push_back(p.view(c));
    } else if (page) {
        Page p = *page;
        p.window = id;
        p.look = l;
        p.scroll = vp.scroll;
        p.active = selected;
        rows.push_back(p.view(c));
    } else if (find_page) {
        FindPage p = *find_page;
        p.window = id;
        p.look = l;
        p.scroll = vp.scroll;
        p.active = selected;
        rows.push_back(p.view(c));
    } else if (markdown) {
        rows.push_back(Markdown{.window = id, .look = l, .text = vp.text, .scroll = vp.scroll, .doc = vp.doc, .active = selected}.view(c));
    } else if (picture) {
        rows.push_back(Picture{.window = id, .look = l, .scroll = vp.scroll, .doc = vp.doc, .active = selected}.view(c));
    } else if (table) {
        rows.push_back(Table{.window = id, .look = l, .scroll = vp.scroll, .state = table, .active = selected}.view(c));
    } else if (pages) {
        rows.push_back(Pages{.window = id, .look = l, .scroll = vp.scroll, .state = pages, .active = selected}.view(c));
    } else if (media) {
        rows.push_back(Media{.window = id, .look = l, .scroll = vp.scroll, .state = media, .active = selected}.view(c));
    } else if (lisp_lines) {
        rows.push_back((v(node(LispLinesView{.look = l, .lines = &lisp_lines->lines, .faces = faces.get(), .cursor_line = lisp_lines->cursor_line, .cursor_col = lisp_lines->cursor_col, .pad_x = TextArea::kTextX}.view(c)))
                        | grow(1) | min_size(0, 0) | clip | on(target::TextArea{id})).build());
    } else {
        // the buffer's own cursor-type (evil's states, which-key's none) wins
        Look tl = l;
        if (caret) tl.caret = *caret;
        rows.push_back(TextArea{.window = id, .look = tl, .selected = selected, .vp = vp, .display = display}.view(c));
    }
    if (lisp_mode_line && !page && !find_page) {
        if (mode_line && !lisp_mode_line->none)
            rows.push_back(FormatLineBar{.window = id, .look = l, .line = *lisp_mode_line, .faces = faces,
                                         .active = selected}.view(c));
    } else if (mode_line)
    rows.push_back(ModeLine{
        .window = id, .look = l, .number = number, .active = selected, .buffer = buffer,
        .point = vp.point, .total_lines = vp.text->line_count(), .recording = recording, .avail = avail,
        .page = page.has_value() || find_page.has_value(),
    }.view(c));
    return (v_list(std::move(rows)) | grow() | min_size(0, 0) | on(target::Pane{id}) |
            role(mayag::a11y::Role::group) | label(buffer.name))
        .build();
}

} // namespace eemacs::gui
