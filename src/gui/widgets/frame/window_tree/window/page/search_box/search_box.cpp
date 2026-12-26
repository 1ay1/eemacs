#include <eemacs/gui/widgets/frame/window_tree/window/page/search_box/search_box.hpp>

#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

namespace eemacs::gui {

Node SearchBox::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    return (h(node(TextField{.look = l, .text = search.text, .placeholder = search.placeholder, .focused = active,
                             .count = search.count, .height = l.sp(40), .size = l.ui + 1.5f, .width = width, .radius = 10}.view(c))) |
            pad(20, 0, 0, 0))
        .build();
}

} // namespace eemacs::gui
