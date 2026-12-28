#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node ListRow::view(const Ctx&, std::vector<Node> cells) const {
    using namespace mayag::dsl;
    const float hgt = height > 0 ? height : look.row_h;
    auto row = h_list(std::move(cells), gap) | mayag::dsl::height(hgt) | pad(0, pad_r, 0, pad_l) | align(mayag::Align::center) |
               when(width > 0, mayag::dsl::width(width)) | when(width > 0, clip) |
               mayag::dsl::role(role) | mayag::dsl::label(label) | when(!tip.empty(), tooltip(tip));
    if (!enabled) return (std::move(row) | radius(corner(6)) | opacity(floats ? 0.4f : 0.55f)).build();
    if (floats) {
        auto one = std::move(row) | radius(corner(7)) | sheet::pick | mayag::dsl::selected(selected) | flag<0>(lit);
        return target ? (std::move(one) | on(*target)).build() : std::move(one).build();
    }
    auto live = std::move(row) | radius(corner(6)) | sheet::row | mayag::dsl::selected(selected) | flag<0>(lit) |
                when(ring, border(1, face::fade(face::fg_accent, 0.75f)));
    return target ? (std::move(live) | on(*target)).build() : std::move(live).build();
}

} // namespace eemacs::gui
