#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>

#include <vector>

namespace eemacs::gui {

Node Hairline::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (down) return (box() | width(1) | when(length > 0, height(length)) | bg(ink)).build();
    if (fill) return (box() | height(1) | width(mayag::pct(100)) | bg(ink)).build();
    if (length > 0) return (box() | height(1) | width(length) | bg(ink)).build();
    return (box() | height(1) | when(grow, mayag::dsl::grow()) | bg(ink)).build();
}

Node TreeGuides::view(const Ctx&) const {
    using namespace mayag::dsl;
    std::vector<Node> lines;
    for (int j = 0; j < depth; ++j)
        lines.push_back((box() | size(1, row_h + 1) | bg(face::line_border) |
                         absolute(j == 0 ? at : indent * static_cast<float>(j) + gap + at, 0)).build());
    return (z(std::move(lines)) | size(indent * static_cast<float>(depth), row_h)).build();
}

} // namespace eemacs::gui
