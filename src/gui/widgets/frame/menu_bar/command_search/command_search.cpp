#include <eemacs/gui/widgets/frame/menu_bar/command_search/command_search.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/key_chord/key_chord.hpp>

namespace eemacs::gui {

Node CommandSearch::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    // what there is room for: the keys go first, then the words
    const bool with_keys = width >= 250, with_words = width >= 110;
    std::vector<Node> parts;
    parts.push_back(icon(c, Icon::search, 13, Rgb_(face::hush)));
    if (with_words) parts.push_back((text_owned(hint) | font(l.ui) | fg(face::hush) | ellipsis | shrink()).build());
    if (with_keys) {
        parts.push_back(spacer().build());
        parts.push_back(KeyChord{.look = l, .keys = keys}.view(c));
    }
    return (h_list(std::move(parts), 8)
            | pad(0, with_words ? 10.0f : 0.0f) | mayag::dsl::width(with_words ? width : 28.0f) | height(l.menu_h - 6) | align(mayag::Align::center) |
            when(!with_words, center) |
            radius(corner(7)) | bg(face::bg_window) | border(1, face::line_border) | pointer_cursor |
            hovered(border(1, face::fade(face::fg_accent, 0.6f)), bg(face::bg_hover)) | pressed(scale(0.99f)) | transition() |
            on(target::CommandSearch{}) | role(mayag::a11y::Role::button) | label(hint) | tooltip("Search for any command", keys))
        .build();
}

} // namespace eemacs::gui
