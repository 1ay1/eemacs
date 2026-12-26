#include <eemacs/gui/widgets/controls/resizer/resizer.hpp>

namespace eemacs::gui {

Node Resizer::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (axis == Axis::column)
        return (v(box() | height(1) | width(mayag::pct(100)) | bg(face::line_border) |
                  group_hovered(bg(face::fg_accent)) | transition())
                | height(kThickness) | width(mayag::pct(100)) | justify(line_at) | group() | bg(ground) |
                cursor(mayag::CursorShape::resize_v) | on(target) | role(mayag::a11y::Role::separator) | tooltip(tip))
            .build();
    return (h(box() | width(line) | radius(line >= 2 ? 1.0f : 0.0f) | bg(face::line_border) | group_hovered(bg(face::fg_accent)) | transition())
            | width(kThickness) | justify(line_at) | group() | bg(ground) |
            cursor(mayag::CursorShape::resize_h) | on(target) | role(mayag::a11y::Role::separator) | tooltip(tip))
        .build();
}

} // namespace eemacs::gui
