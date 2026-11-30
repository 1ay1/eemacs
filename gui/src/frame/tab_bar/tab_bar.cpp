#include <eemacs/gui/frame/tab_bar/tab_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node TabBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    std::vector<Node> kids;
    for (std::size_t k = 0; k < tabs.size(); ++k) {
        const auto i = static_cast<std::uint8_t>(k);
        const bool cur = static_cast<int>(k) == current;
        Node close = (h(node(icon(c, Icon::close, 11, Rgb_(face::fg_dim)))) | size(16, 16) | center |
                      sheet::icon_button | opacity(cur ? 0.9f : 0.0f) | group_hovered(opacity(1.0f)) |
                      transition() | on(target::TabClose{i}) | tooltip("Close tab", l.plain ? "" : "C-x t 0"))
                         .build();
        auto pill = h(text_owned(std::to_string(k + 1)) | font(l.ui_small) | monospace |
                          fg(cur ? face::fg_accent : face::fg_faint),
                      text_owned(tabs[k]) | font(l.ui) | fg(cur ? face::fg_default : face::fg_dim),
                      node(std::move(close)))
                    | gap(7) | pad(0, 6, 0, 10) | height(26) | align(mayag::Align::center) | radius(corner(7)) | group() |
                    pointer_cursor | on(target::Tab{i}) | role(mayag::a11y::Role::tab) | label(tabs[k]);
        kids.push_back(cur ? (std::move(pill) | bg(face::bg_window) | border(1, face::line_border)).build()
                           : (std::move(pill) | hovered(bg(face::bg_hover)) | transition()).build());
    }
    kids.push_back((h(node(icon(c, Icon::plus, 13, Rgb_(face::fg_dim)))) | size(24, 24) | center |
                    sheet::icon_button | on(target::TabNew{}) | tooltip("New tab", l.plain ? "" : "C-x t 2"))
                       .build());
    return (h(h_list(std::move(kids), 4) | align(mayag::Align::center), spacer())
            | height(l.tab_h) | width(pct(100)) | pad(0, 8) | align(mayag::Align::center) | bg(face::bg_frame) |
            role(mayag::a11y::Role::list) | label("tabs"))
        .build();
}

} // namespace eemacs::gui
