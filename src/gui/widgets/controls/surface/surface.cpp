#include <eemacs/gui/widgets/controls/surface/surface.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>

namespace eemacs::gui {

Node Card::view(const Ctx& c, std::vector<Node> rows) const {
    using namespace mayag::dsl;
    std::vector<Node> all;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rules && i > 0) all.push_back(Hairline{}.view(c));
        all.push_back(std::move(rows[i]));
    }
    return (v_list(std::move(all)) | mayag::dsl::width(width) | radius(corner(12)) | clip | sheet::card).build();
}

Node Surface::view(const Ctx&, std::vector<Node> rows) const {
    using namespace mayag::dsl;
    return (v_list(std::move(rows), gap) | mayag::dsl::pad(pad) | when(min_w > 0, min_size(min_w, 0)) |
            when(width > 0, mayag::dsl::width(width)) | mayag::dsl::radius(radius > 0 ? radius : look.radius_lg) | sheet::popup |
            mayag::dsl::role(role) | when(!label.empty(), mayag::dsl::label(label)))
        .build();
}

Node PanelHeader::view(const Ctx&, std::vector<Node> tools) const {
    using namespace mayag::dsl;
    const Look& l = look;
    std::vector<Node> cells;
    cells.push_back((text_owned(title) | font(l.ui_small - 0.5f) | semibold | tracking(0.8f) | fg(face::fg_dim) | ellipsis |
                     shrink() | min_size(0, 0))
                        .build());
    cells.push_back(spacer().build());
    for (auto& t : tools) cells.push_back(std::move(t));
    return (h_list(std::move(cells), l.gap) | height(l.tab_h) | mayag::dsl::pad(0, l.pad + 2, 0, l.pad + 4) | align(mayag::Align::center))
        .build();
}

} // namespace eemacs::gui
