#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>

#include <algorithm>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Thumb::view(const Ctx&) const {
    using namespace mayag::dsl;
    std::vector<Node> bar;
    if (total > shown && shown > 0) {
        const float th = std::max(18.0f, track * static_cast<float>(shown) / static_cast<float>(total));
        const float ty = (track - th) * static_cast<float>(offset) / static_cast<float>(std::max(1, total - shown));
        bar.push_back((box() | size(width, th) | radius(corner(width * 0.5f)) | bg(face::fade(face::fg_default, 0.24f)) |
                       absolute(0, ty) | transition())
                          .build());
    }
    return (h_list(std::move(bar)) | size(width, track)).build();
}

Node Backdrop::view(const Ctx&, Node panel) const {
    using namespace mayag::dsl;
    // A window-sized strip: it centres the panel without percentages (an
    // overlay is measured against the window), darkens the frame behind it,
    // fading in with the panel, and a click on it closes what it holds.
    using Black = mayag::Color<mayag::Srgb>;
    auto strip = h(spacer(), v(node(std::move(panel))) | pad(centred ? 0.0f : top, 0, 0, 0), spacer()) |
                 size(window.x, window.y) | align(centred ? mayag::Align::center : mayag::Align::start) |
                 bg(Black(0, 0, 0, dim ? 0.45f : 0.0f)) |
                 starting(bg(Black(0, 0, 0, 0.0f))) | transition(mayag::transition_props::color);
    return target ? (std::move(strip) | on(*target)).build() : std::move(strip).build();
}

} // namespace eemacs::gui
