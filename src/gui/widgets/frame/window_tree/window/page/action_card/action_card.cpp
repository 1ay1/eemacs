#include <eemacs/gui/widgets/frame/window_tree/window/page/action_card/action_card.hpp>
#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>

#include <algorithm>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>

namespace eemacs::gui {

Node ActionCard::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const Action& a = action;
    std::vector<Node> right;
    if (!a.keys.empty()) right.push_back(Kbd{.look = l, .keys = a.keys}.view(c));
    const float keys_w = a.keys.empty() ? 0.0f : 12 + 14 + l.advance(c, a.keys, l.ui_small, true);
    const float text_w = std::max(80.0f, width - 24 - 34 - 12 - keys_w);
    return (h(node(IconTile{.icon = a.icon}.view(c)),
              v(text_owned(a.title) | font(l.ui + 0.5f) | semibold | fg(face::fg_default),
                text_owned(a.summary) | font(l.ui_small) | line_height(1.35f) | fg(face::fg_faint) |
                    wrap_text | mayag::dsl::width(text_w))
                  | gap(3) | grow() | min_size(0, 0),
              h_list(std::move(right)))
            | gap(12) | pad(12, 12) | mayag::dsl::width(width) | min_size(0, 64) | align(mayag::Align::center) | radius(corner(11)) |
            sheet::card_button |
            on(target::PageAction{window, index}) |
            role(mayag::a11y::Role::button) | label(a.title) | tooltip(a.summary, a.keys))
        .build();
}

} // namespace eemacs::gui
