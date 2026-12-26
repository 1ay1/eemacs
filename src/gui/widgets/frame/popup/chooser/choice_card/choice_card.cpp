#include <eemacs/gui/widgets/frame/popup/chooser/choice_card/choice_card.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>

namespace eemacs::gui {

Node ChoiceCard::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const Option& o = option;
    std::vector<Node> pts;
    for (const auto& p : o.points)
        pts.push_back((h(node(icon(c, Icon::check, 12, Rgb_(face::fg_success))),
                         text_owned(p) | font(l.ui_small + 0.5f) | fg(face::fg_dim) | wrap_text | mayag::dsl::width(width - 2 * 18 - 20))
                       | gap(8) | align(mayag::Align::start))
                          .build());
    auto card = v(node(IconTile{.icon = o.icon, .size = 44, .glyph = 20, .radius = 12}.view(c)),
                  text_owned(o.title) | font(l.ui + 4) | bold | fg(face::fg_default) | pad(14, 0, 0, 0),
                  text_owned(o.summary) | font(l.ui) | line_height(1.45f) | fg(face::fg_dim) | wrap_text |
                      mayag::dsl::width(width - 2 * 18) | pad(4, 0, 12, 0),
                  v_list(std::move(pts), 7))
                | mayag::dsl::width(width) | pad(18) | radius(corner(14)) | on(target::ChooserOption{index}) |
                role(mayag::a11y::Role::button) | label(o.title);
    return selected ? (std::move(card) | pointer_cursor | bg(face::fade(face::fg_accent, 0.07f)) | border(2, face::fg_accent)).build()
                    : (std::move(card) | sheet::card_button).build();
}

} // namespace eemacs::gui
