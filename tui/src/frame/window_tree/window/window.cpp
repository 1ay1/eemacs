#include <eemacs/tui/frame/window_tree/window/window.hpp>

#include <maya/dsl.hpp>

namespace eemacs::tui {

Element Window::view() const {
    using namespace maya::dsl;
    std::vector<Element> rows;
    if (tabs)
        rows.push_back(TabLine{
            .window = id, .tabs = *tabs, .current = current_tab, .active = selected, .ix = ix,
        });
    if (header_line && !page)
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
    } else {
        rows.push_back(TextArea{
            .window = id, .selected = selected, .vp = vp, .display = display, .ix = ix,
        });
    }
    if (mode_line)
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
