#include <eemacs/gui/widgets/frame/window_tree/window/text_area/caret/caret.hpp>

#include <algorithm>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Caret::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float cw = l.cell_w, lh = l.line_h;
    const float w = cw * static_cast<float>(std::max(1, cells));   // (a block is as wide as what it is on)
    std::vector<Node> layers;
    // the dark half of a blink is the same mark at no opacity (the text area's
    // clock says how lit it is: a spring here kept every frame of the blink busy)
    const auto shown = [&](auto mark) { layers.push_back((std::move(mark) | opacity(glow)).build()); };
    const auto quiet = face::fade(face::cursor, 0.45f);
    if (selected && l.caret == Look::Caret::none) {
        // cursor-type nil: nothing drawn
    } else if (selected && l.caret == Look::Caret::bar) {
        shown(box() | size(2, lh - 2) | radius(corner(1)) | bg(face::cursor) | absolute(-1, 1));
    } else if (selected && l.caret == Look::Caret::underline) {
        shown(box() | size(w, 2) | radius(corner(1)) | bg(face::cursor) | absolute(0, lh - 3));
    } else if (selected) {
        shown(h(text_owned(under) | font(l.code) | monospace | no_ligatures | fg(face::bg_window)) |
              size(w, lh) | center | radius(corner(2)) | bg(face::cursor) | absolute(0, 0));
    } else if (l.caret == Look::Caret::none) {
        // nothing here either
    } else if (l.caret == Look::Caret::bar) {   // a pane without the keys: where its cursor waits, quietly
        layers.push_back((box() | size(2, lh - 2) | radius(corner(1)) | bg(quiet) | absolute(-1, 1)).build());
    } else if (l.caret == Look::Caret::underline) {
        layers.push_back((box() | size(w, 2) | radius(corner(1)) | bg(quiet) | absolute(0, lh - 3)).build());
    } else {
        layers.push_back((box() | size(w, lh) | radius(corner(2)) | border(1.5f, face::fade(face::cursor, 0.7f)) |
                          absolute(0, 0))
                             .build());
    }
    // the caret's node only anchors popups: a press on it is a press in the
    // text (else a drag from point, or a double click's second press, was lost)
    layers.push_back((box() | size(w, lh) | absolute(0, 0) | on(target::TextArea{window})).build());
    return (z(std::move(layers)) | size(w, lh) | absolute(at.x, at.y) | transition() | on(target::Cursor{window})).build();
}

} // namespace eemacs::gui
