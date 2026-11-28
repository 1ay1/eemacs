#include <eemacs/gui/frame/window_tree/divider/divider.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Divider::view(const Ctx&) const {
    using namespace mayag::dsl;
    return (h(box() | width(2) | radius(1) | bg(face::line_border) |
              group_hovered(bg(face::fg_accent)) | transition())
            | width(5) | justify(mayag::Justify::center) | group() | bg(face::bg_frame) |
            cursor(mayag::CursorShape::resize_h) | on(target::Divider{split, index}) |
            role(mayag::a11y::Role::separator) | tooltip("Drag to resize — double-click: balance"))
        .build();
}

} // namespace eemacs::gui
