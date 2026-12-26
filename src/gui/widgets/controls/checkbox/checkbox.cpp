#include <eemacs/gui/widgets/controls/checkbox/checkbox.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Checkbox::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const bool on_ = state != State::empty;
    Node mark = state == State::ticked ? icon(c, Icon::check, 10, Rgb_(face::fg_on_accent))
              : state == State::partly ? icon(c, Icon::minus, 10, Rgb_(face::fg_on_accent)) : box().build();
    auto b = h(h(node(std::move(mark))) | size(14, 14) | center | radius(corner(3.5f)) |
                   bg(on_ ? face::fg_accent : face::fade(face::fg_default, 0.04f)) |
                   border(1, on_ ? face::fg_accent : face::fade(face::fg_default, 0.30f)) |
                   group_hovered(border(1, face::fg_accent)) | transition())
             | size(22, 22) | center | group() | checked(on_) | when(!tip.empty(), tooltip(tip)) |
             role(mayag::a11y::Role::checkbox) | mayag::dsl::label(label);
    return target ? (std::move(b) | pointer_cursor | on(*target)).build() : std::move(b).build();
}

} // namespace eemacs::gui
