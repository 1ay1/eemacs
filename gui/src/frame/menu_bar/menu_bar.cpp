#include <eemacs/gui/frame/menu_bar/menu_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node MenuBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;

    std::vector<Node> left;
    left.push_back((h(text<"e"> | font(13) | bold | fg(face::fg_on_accent)) | size(20, 20) | center | radius(corner(6)) |
                    linear_gradient(mayag::Color<mayag::Srgb>(face::fg_accent),
                                    mayag::Color<mayag::Srgb>(face::fl_function)) |
                    margin(0, 8, 0, 4) | role(mayag::a11y::Role::image) | label("eemacs"))
                       .build());
    for (std::size_t i = 0; i < titles.size(); ++i) {
        const MenuId id = i < ids.size() ? ids[i] : MenuId{static_cast<std::uint8_t>(i)};
        const bool is_open = open == id;
        auto title = h(text_owned(titles[i]) | font(l.ui) | fg(is_open ? face::fg_default : face::fg_dim))
                     | pad(3, 9) | sheet::chip | on(target::MenuTitle{id}) | role(mayag::a11y::Role::menu_item) |
                     label(titles[i]);
        left.push_back(is_open ? (std::move(title) | bg(face::bg_selected)).build() : std::move(title).build());
    }

    Node search = (h(node(icon(c, Icon::search, 13, Rgb_(face::fg_faint))),
                     text_owned(search_hint) | font(l.ui) | fg(face::fg_faint),
                     spacer(),
                     h(text_owned(search_keys) | font(l.ui_small) | monospace | fg(face::fg_dim)) | sheet::kbd)
                   | gap(8) | pad(0, 10) | width(340) | height(24) | align(mayag::Align::center) | radius(corner(7)) |
                   bg(face::bg_window) | border(1, face::line_border) | pointer_cursor |
                   hovered(border(1, face::fade(face::fg_accent, 0.6f))) |
                   on(target::CommandSearch{}) | tooltip("Search for any command", search_keys))
                      .build();

    return (h(h_list(std::move(left), 1) | align(mayag::Align::center),
              spacer(), node(std::move(search)), spacer(),
              text_owned(status) | font(l.ui_small) | fg(face::fg_faint))
            | height(l.menu_h) | width(pct(100)) | pad(0, 10) | align(mayag::Align::center) | bg(face::bg_frame) |
            role(mayag::a11y::Role::group) | label("menu bar"))
        .build();
}

} // namespace eemacs::gui
