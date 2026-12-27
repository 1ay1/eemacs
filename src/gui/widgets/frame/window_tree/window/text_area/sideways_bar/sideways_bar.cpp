#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sideways_bar/sideways_bar.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node SidewaysBar::view(const Ctx&) const {
    using namespace mayag::dsl;
    return (h_list(std::vector<Node>{(box() | size(thumb_w, 6) | radius(corner(3)) | bg(face::fade(face::fg_default, 0.18f)) |
                                      group_hovered(bg(face::fade(face::fg_default, 0.38f))) | transition() |
                                      absolute(thumb_x, 3)).build()})
            | size(width, kHeight) | group() | cursor(mayag::CursorShape::arrow) | on(target::SideBar{window}) |
            absolute(0, top) | role(mayag::a11y::Role::slider) | label("sideways scroll bar"))
        .build();
}

} // namespace eemacs::gui
