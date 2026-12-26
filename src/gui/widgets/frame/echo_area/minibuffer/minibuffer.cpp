#include <eemacs/gui/widgets/frame/echo_area/minibuffer/minibuffer.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

namespace eemacs::gui {

Node Minibuffer::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    const float hgt = l.control_h + 2;
    std::vector<Node> field;
    field.push_back(InputLine{.look = l, .text = input, .cursor = cursor, .size = l.ui + 1, .height = hgt - 4}.view(c));
    if (input.empty() && default_value)
        field.push_back((text_owned("default: " + *default_value) | font(l.ui) | italic | fg(face::fg_faint)).build());
    Node box_ = (h_list(std::move(field), 8) | pad(0, l.pad) | grow() | height(hgt) | align(mayag::Align::center) |
                 radius(corner(7)) | bg(face::bg_window) | border(1.5f, face::fade(face::fg_accent, 0.75f)) |
                 text_cursor | on(target::Minibuffer{}) | role(mayag::a11y::Role::text_field) | label(prompt))
                    .build();

    std::vector<Node> row;
    if (count) row.push_back((text_owned(*count) | font(l.ui_small) | monospace | fg(face::fg_faint) |
                              width(56) | text_align(mayag::TextAlign::right)).build());
    row.push_back((text_owned(prompt) | font(l.ui) | semibold | fg(face::fg_accent)).build());
    row.push_back(std::move(box_));
    return (h_list(std::move(row), 10) | pad(6, 12) | width(pct(100)) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
