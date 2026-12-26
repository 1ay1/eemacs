#include <eemacs/gui/widgets/frame/window_tree/window/text_area/caret/caret.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Caret::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float cw = l.cell_w, lh = l.line_h;
    std::vector<Node> layers;
    if (selected && (l.caret == Look::Caret::none || !lit)) {
        // cursor-type nil, or the dark half of a blink: nothing drawn
    } else if (selected && l.caret == Look::Caret::bar) {
        layers.push_back((box() | size(2, lh - 2) | radius(corner(1)) | bg(face::cursor) | absolute(-1, 1)).build());
    } else if (selected && l.caret == Look::Caret::underline) {
        layers.push_back((box() | size(cw, 2) | radius(corner(1)) | bg(face::cursor) | absolute(0, lh - 3)).build());
    } else if (selected) {
        layers.push_back((h(text_owned(under) | font(l.code) | monospace | no_ligatures | fg(face::bg_window)) |
                          size(cw, lh) | center | radius(corner(2)) | bg(face::cursor) | absolute(0, 0))
                             .build());
    } else {
        layers.push_back((box() | size(cw, lh) | radius(corner(2)) | border(1.5f, face::fade(face::cursor, 0.7f)) |
                          absolute(0, 0))
                             .build());
    }
    // the caret's node only anchors popups: a press on it is a press in the
    // text (else a drag from point, or a double click's second press, was lost)
    layers.push_back((box() | size(cw, lh) | absolute(0, 0) | on(target::TextArea{window})).build());
    return (z(std::move(layers)) | size(cw, lh) | absolute(at.x, at.y) | transition() | on(target::Cursor{window})).build();
}

} // namespace eemacs::gui
