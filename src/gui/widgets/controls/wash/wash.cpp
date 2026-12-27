#include <eemacs/gui/widgets/controls/wash/wash.hpp>

#include <eemacs/gui/core/look.hpp>

namespace eemacs::gui {

Node Wash::view(const Ctx&) const {
    using namespace mayag::dsl;
    auto b = box() | mayag::dsl::size(size.x, size.y) | when(radius > 0, mayag::dsl::radius(corner(radius))) | bg(ink) |
             absolute(at.x, at.y);
    return edge ? (std::move(b) | border(1, *edge)).build() : std::move(b).build();
}

} // namespace eemacs::gui
