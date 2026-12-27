#include <eemacs/gui/widgets/frame/child_frame/child_frame.hpp>

#include <algorithm>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node ChildFrameView::view(const Ctx& c) const {
    using namespace mayag::dsl;
    if (!window) return (box() | size(0, 0)).build();
    const Look& l = look;
    Window w = *window;
    w.look = l;
    const float cw = l.cell_w, lh = l.line_h;
    const float bw = static_cast<float>(std::max(0, border));
    return (h(node(w.view(c))) | size(static_cast<float>(width) * cw + TextArea::kTextX * 2 + Gutter{.look = l, .numbers = LineNumbers::off}.px_width(),
                                      static_cast<float>(height) * lh + 4) |
            clip | bg(face::bg_popup) | mayag::dsl::border(bw, face::line_strong) | radius(l.radius) |
            shadow(18, mayag::rgba<0x00000055>))
        .build();
}

} // namespace eemacs::gui
