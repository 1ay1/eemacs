#include <eemacs/tui/widgets/frame/window_tree/window/window.hpp>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/lisp_face.hpp>

namespace eemacs::tui {

Element Window::view() const {
    using namespace maya::dsl;
    std::vector<Element> rows;
    // Lisp's own line when it customized one (none: no line), else ours
    const auto lisp_row = [&](const eemacs::core::FormatLine& l, Face base, std::uint8_t which) {
        if (!l.none)
            rows.push_back(Element(FormatRow{.line = l, .faces = faces, .base = base}) |
                           region(target::FormatLinePart{id, which}));
    };
    if (lisp_tab_line) lisp_row(*lisp_tab_line, Face::tab_line, 2);
    else if (tabs && !utility)
        rows.push_back(TabLine{
            .window = id, .tabs = *tabs, .current = current_tab, .active = selected, .ix = ix, .preview = preview_offer,
        });
    if (lisp_header_line) lisp_row(*lisp_header_line, Face::header_line, 1);
    else if (header_line && !page && !utility)
        rows.push_back(HeaderLine{
            .window = id,
            .dirs = buffer.dirs,
            .file = buffer.name,
            .symbol = buffer.which_function,
            .active = selected,
            .ix = ix,
        });
    if (page) {
        Page p = *page;
        p.window = id;
        p.active = selected;
        p.ix = ix;
        rows.push_back((v(Element(p)) | grow(1)).build());
    } else if (picture) {
        rows.push_back(PictureView{.window = id, .state = picture});
    } else if (media) {
        rows.push_back(MediaView{.window = id, .state = media});
    } else if (document) {
        rows.push_back(Document{.window = id, .text = vp.text, .state = document, .selected = selected, .ix = ix});
    } else if (table) {
        rows.push_back(Table{.window = id, .state = table, .selected = selected, .ix = ix});
    } else {
        // what the GUI applies (view.cpp): app buffers drop editing chrome,
        // a buffer's own numbers / trailing / cursor shape win
        Display d = display;
        if (app_buffer || utility) {
            d.numbers = LineNumbers::off;
            d.fill_column.reset();
        }
        if (utility) {
            d.scroll_bar = false;
            d.hl_line = false;
        }
        if (lisp_numbers) d.numbers = *lisp_numbers;
        if (no_trailing) d.trailing_whitespace = false;
        if (caret) d.caret = *caret;
        rows.push_back(TextArea{
            .window = id, .selected = selected, .keys = keys, .vp = vp, .display = d, .ix = ix,
        });
    }
    if (lisp_mode_line) lisp_row(*lisp_mode_line, selected ? Face::mode_line : Face::mode_line_inactive, 0);
    else if (mode_line && !utility)
        rows.push_back(ModeLine{
            .window = id,
            .number = number,
            .active = selected,
            .buffer = buffer,
            .point = vp.point,
            .total_lines = vp.text->line_count(),
            .recording = recording,
            .ix = ix,
        });
    return (v(std::move(rows)) | grow(1)).build();
}

} // namespace eemacs::tui
