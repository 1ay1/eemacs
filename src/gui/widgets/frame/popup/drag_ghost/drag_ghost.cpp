#include <eemacs/gui/widgets/frame/popup/drag_ghost/drag_ghost.hpp>

#include <mayag/widget/file_icon.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node DragGhost::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    std::vector<Node> rows;
    rows.push_back((h(node(file_icon(c.theme, name, 13).build()), text_owned(name) | font(l.ui) | semibold | fg(face::fg_default))
                    | gap(7) | align(mayag::Align::center)).build());
    if (!hint.empty())
        rows.push_back((text_owned(hint) | font(l.ui_small) | fg(can ? face::fg_accent : face::fg_dim)).build());
    return (v_list(std::move(rows), 3) | pad(7, 11) | radius(corner(7)) | bg(face::bg_popup) | border(1, face::line_strong) |
            shadow(14, mayag::rgba<0x00000050>) | opacity(0.96f))
        .build();
}

} // namespace eemacs::gui
