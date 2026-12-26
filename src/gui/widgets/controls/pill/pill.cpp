#include <eemacs/gui/widgets/controls/pill/pill.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Pill::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    auto b = h(text_owned(text) | font(l.ui_small + 0.5f) | semibold | fg(primary ? face::fg_accent : face::fg_default))
             | height(26) | pad(0, 12) | center | radius(corner(7)) | pointer_cursor | transition() | on(target) |
             role(mayag::a11y::Role::button) | label(text);
    return primary ? (std::move(b) | bg(face::fade(face::fg_accent, 0.13f)) | border(1, face::fade(face::fg_accent, 0.40f)) |
                      hovered(bg(face::fade(face::fg_accent, 0.26f)), border(1, face::fg_accent))).build()
                   : (std::move(b) | bg(face::fade(face::fg_default, 0.07f)) | border(1, face::line_border) |
                      hovered(bg(face::bg_hover))).build();
}

Node Link::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const std::string& said = label.empty() ? text : label;
    if (small)
        return (text_owned(text) | font(size > 0 ? size : l.ui_small) | semibold | fg(face::fg_accent) | pad(1, 5) |
                radius(corner(5)) | pointer_cursor | hovered(bg(face::fade(face::fg_accent, 0.12f))) | on(target) |
                role(mayag::a11y::Role::link) | mayag::dsl::label(said))
            .build();
    return (text_owned(text) | font(size > 0 ? size : l.ui) | semibold | fg(face::fg_accent) | pad(3, 6) |
            radius(corner(6)) | pointer_cursor | hovered(bg(face::fade(face::fg_accent, 0.12f))) | transition() |
            on(target) | role(mayag::a11y::Role::link) | mayag::dsl::label(said))
        .build();
}

Node SectionLabel::view(const Ctx&) const {
    using namespace mayag::dsl;
    return (text_owned(text) | font(look.ui_small - 1) | semibold | tracking(0.9f) | fg(face::fg_faint) | pad(26, 2, 10, 2))
        .build();
}

} // namespace eemacs::gui
