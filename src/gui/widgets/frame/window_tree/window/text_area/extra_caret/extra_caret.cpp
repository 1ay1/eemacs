#include <eemacs/gui/widgets/frame/window_tree/window/text_area/extra_caret/extra_caret.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node ExtraCaret::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float cw = l.cell_w, lh = l.line_h;
    const auto blinking = [&](auto mark) { return (std::move(mark) | opacity(glow)).build(); };
    if (l.caret == Look::Caret::bar)
        return blinking(box() | size(2, lh - 2) | radius(corner(1)) | bg(face::cursor) | absolute(at.x - 1, at.y + 1));
    if (l.caret == Look::Caret::underline)
        return blinking(box() | size(cw, 2) | radius(corner(1)) | bg(face::cursor) | absolute(at.x, at.y + lh - 3));
    if (l.caret == Look::Caret::none) return (box() | size(0, 0) | absolute(at.x, at.y)).build();   // cursor-type nil: nothing drawn
    return blinking(box() | size(cw, lh) | radius(corner(2)) | bg(face::fade(face::cursor, 0.55f)) | absolute(at.x, at.y));
}

} // namespace eemacs::gui
