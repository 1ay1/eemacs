#include <eemacs/gui/widgets/frame/menu_bar/command_search/command_search.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>

namespace eemacs::gui {

Node CommandSearch::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    return (h(node(icon(c, Icon::search, 13, Rgb_(face::fg_faint))),
              text_owned(hint) | font(l.ui) | fg(face::fg_faint),
              spacer(),
              node(Kbd{.look = l, .keys = keys}.view(c)))
            | gap(8) | pad(0, 10) | mayag::dsl::width(width) | height(l.menu_h - 6) | align(mayag::Align::center) |
            radius(corner(7)) | bg(face::bg_window) | border(1, face::line_border) | pointer_cursor |
            hovered(border(1, face::fade(face::fg_accent, 0.6f)), bg(face::bg_hover)) | pressed(scale(0.99f)) | transition() |
            on(target::CommandSearch{}) | role(mayag::a11y::Role::button) | label(hint) | tooltip("Search for any command", keys))
        .build();
}

} // namespace eemacs::gui
