#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sideline/sideline.hpp>

#include <eemacs/gui/widgets/controls/badge/badge.hpp>

namespace eemacs::gui {

Node Sideline::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    return (h(node(Dot{.ink = ink, .size = 6}.view(c)),
              text_owned(message) | font(l.ui_small) | fg(ink) | ellipsis | shrink() | min_size(0, 0))
            | gap(6) | pad(1, 8) | radius(corner(5)) | bg(face::fade(ink, 0.12f)) | height(l.line_h - 4) | clip |
            align(mayag::Align::center) | max_size(max_w, l.line_h))
        .build();
}

Node LineNote::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    return (h(text_owned(text) | font(l.ui_small) | fg(face::fade(face::fg_default, 0.30f)) | ellipsis | shrink() | min_size(0, 0)) |
            align(mayag::Align::center) | height(l.line_h) | max_size(max_w, l.line_h) | clip)
        .build();
}

} // namespace eemacs::gui
