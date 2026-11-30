#include <eemacs/gui/frame/popup/chooser/chooser.hpp>

#include <algorithm>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node Chooser::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const float win = window_w > 0 ? window_w : c.size.x;
    const float win_h = c.size.y;
    const int n = std::max(1, static_cast<int>(options.size()));
    constexpr float kGap = 14, kPad = 28;
    const float panel_w = std::clamp(win - 80.0f, 360.0f, 760.0f);
    const bool side_by_side = panel_w >= 600;
    const float card_w = side_by_side ? (panel_w - 2 * kPad - kGap * static_cast<float>(n - 1)) / static_cast<float>(n)
                                      : panel_w - 2 * kPad;

    std::vector<Node> cards;
    for (std::size_t i = 0; i < options.size(); ++i) {
        const Option& o = options[i];
        const bool sel = static_cast<int>(i) == selected;
        std::vector<Node> pts;
        for (const auto& p : o.points)
            pts.push_back((h(node(icon(c, Icon::check, 12, Rgb_(face::fg_success))),
                             text_owned(p) | font(l.ui_small + 0.5f) | fg(face::fg_dim) | wrap_text |
                                 width(card_w - 2 * 18 - 20))
                           | gap(8) | align(mayag::Align::start))
                              .build());
        auto card = v(h(node(icon(c, o.icon, 20, Rgb_(face::fg_accent)))) | size(44, 44) | center | radius(corner(12)) |
                          bg(face::fade(face::fg_accent, sel ? 0.22f : 0.12f)),
                      text_owned(o.title) | font(l.ui + 4) | bold | fg(face::fg_default) | pad(14, 0, 0, 0),
                      text_owned(o.summary) | font(l.ui) | line_height(1.45f) | fg(face::fg_dim) | wrap_text |
                          width(card_w - 2 * 18) | pad(4, 0, 12, 0),
                      v_list(std::move(pts), 7))
                    | width(card_w) | pad(18) | radius(corner(14)) | pointer_cursor |
                    on(target::ChooserOption{static_cast<std::uint8_t>(i)}) |
                    role(mayag::a11y::Role::button) | label(o.title);
        cards.push_back(sel ? (std::move(card) | bg(face::fade(face::fg_accent, 0.07f)) |
                               border(2, face::fg_accent)).build()
                            : (std::move(card) | bg(face::fade(face::fg_default, 0.03f)) | border(1, face::line_border) |
                               hovered(border(1, face::fade(face::fg_accent, 0.6f)))).build());
    }

    Node choices = side_by_side ? (h_list(std::move(cards), kGap) | align(mayag::Align::stretch)).build()
                                : v_list(std::move(cards), kGap).build();
    const auto kbd_hint = [&](std::string_view k, std::string_view what) {
        return (h(h(text_owned(std::string(k)) | font(l.ui_small - 0.5f) | fg(face::fg_dim)) | sheet::kbd,
                  text_owned(std::string(what)) | font(l.ui_small) | fg(face::fg_faint))
                | gap(6) | align(mayag::Align::center))
            .build();
    };
    Node panel = (v(h(text<"e"> | font(18) | bold | fg(face::fg_on_accent)) | size(38, 38) | center | radius(corner(11)) |
                        linear_gradient(Rgb_(face::fg_accent), Rgb_(face::fl_function)),
                    text_owned(title) | font(24) | bold | tracking(-0.3f) | fg(face::fg_default) | pad(16, 0, 0, 0),
                    text_owned(subtitle) | font(l.ui + 1) | line_height(1.45f) | fg(face::fg_dim) | wrap_text |
                        width(panel_w - 2 * kPad) | pad(6, 0, 22, 0),
                    node(std::move(choices)),
                    h(text_owned(hint) | font(l.ui_small) | fg(face::fg_faint), spacer(),
                      node(kbd_hint("\u2190\u2192", "choose")), node(kbd_hint("\u21A9", "continue")))
                        | gap(14) | align(mayag::Align::center) | pad(20, 0, 0, 0))
                  | width(panel_w) | pad(kPad) | radius(corner(18)) | sheet::popup |
                  role(mayag::a11y::Role::dialog) | label(title))
                     .build();

    return (h(spacer(), v(spacer(), node(std::move(panel)), spacer()), spacer()) | size(win, win_h) |
            bg(mayag::Color<mayag::Srgb>(0, 0, 0, 0.55f)) | on(target::Backdrop{}))
        .build();
}

} // namespace eemacs::gui
