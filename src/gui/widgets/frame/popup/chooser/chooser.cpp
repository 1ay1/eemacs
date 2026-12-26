#include <eemacs/gui/widgets/frame/popup/chooser/chooser.hpp>

#include <algorithm>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>
#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>
#include <eemacs/gui/widgets/controls/key_hint/key_hint.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>

namespace eemacs::gui {

Node Chooser::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float win = window_w > 0 ? window_w : c.size.x;
    const int n = std::max(1, static_cast<int>(options.size()));
    constexpr float kGap = 14, kPad = 28;
    const float panel_w = std::clamp(win - 80.0f, 360.0f, 760.0f);
    const bool side_by_side = panel_w >= 600;
    const float card_w = side_by_side ? (panel_w - 2 * kPad - kGap * static_cast<float>(n - 1)) / static_cast<float>(n)
                                      : panel_w - 2 * kPad;

    std::vector<Node> cards;
    for (std::size_t i = 0; i < options.size(); ++i)
        cards.push_back(ChoiceCard{.look = l, .index = static_cast<std::uint8_t>(i), .option = options[i],
                                   .selected = static_cast<int>(i) == selected, .width = card_w}.view(c));
    Node choices = side_by_side ? (h_list(std::move(cards), kGap) | align(mayag::Align::stretch)).build()
                                : v_list(std::move(cards), kGap).build();
    const auto kbd_hint = [&](std::string_view k, std::string_view what) {
        return KeyHint{.look = l, .keys = std::string(k), .does = std::string(what)}.view(c);
    };
    std::vector<Node> rows;
    rows.push_back((h(node(BrandMark{.size = 38}.view(c)))).build());
    rows.push_back((text_owned(title) | font(24) | bold | tracking(-0.3f) | fg(face::fg_default) | pad(16, 0, 0, 0)).build());
    rows.push_back((text_owned(subtitle) | font(l.ui + 1) | line_height(1.45f) | fg(face::fg_dim) | wrap_text |
                    width(panel_w - 2 * kPad) | pad(6, 0, 22, 0)).build());
    rows.push_back(std::move(choices));
    rows.push_back((h(text_owned(hint) | font(l.ui_small) | fg(face::fg_faint), spacer(),
                      node(kbd_hint("\u2190\u2192", "choose")), node(kbd_hint("\u21A9", "continue")))
                    | gap(14) | align(mayag::Align::center) | pad(20, 0, 0, 0)).build());
    Node panel = Surface{.look = l, .pad = kPad, .width = panel_w, .radius = corner(18), .label = title,
                         .role = mayag::a11y::Role::dialog}.view(c, std::move(rows));
    // a question that must be answered: always dimmed, always in the middle
    return Backdrop{.look = l, .window = {win, c.size.y}, .centred = true, .dim = true, .target = target::Backdrop{}}
        .view(c, std::move(panel));
}

} // namespace eemacs::gui
