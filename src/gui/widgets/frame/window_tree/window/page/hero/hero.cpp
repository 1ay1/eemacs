#include <eemacs/gui/widgets/frame/window_tree/window/page/hero/hero.hpp>
#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node PageHero::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    std::vector<Node> col;
    if (badge) {
        col.push_back((h(node(IconTile{.icon = *badge, .size = 42, .glyph = 20, .radius = 12}.view(c)),
                         text_owned(title) | font(26) | bold | tracking(-0.3f) | fg(face::fg_default))
                       | gap(14) | align(mayag::Align::center))
                          .build());
    } else {
        col.push_back((h(node(BrandMark{.size = 52, .lifted = true}.view(c)))).build());
        col.push_back((text_owned(title) | font(30) | bold | tracking(-0.4f) | fg(face::fg_default) | pad(18, 0, 0, 0))
                          .build());
    }
    if (!tagline.empty())
        col.push_back((text_owned(tagline) | font(l.ui + 2) | line_height(1.5f) | fg(face::fg_dim) | wrap_text |
                       mayag::dsl::width(width) | pad(badge ? 12 : 6, 0, 0, 0))
                          .build());
    return v_list(std::move(col)).build();
}

} // namespace eemacs::gui
