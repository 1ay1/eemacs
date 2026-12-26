#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>

#include <cmath>

#include <eemacs/gui/core/look.hpp>

namespace eemacs::gui {

Node BrandMark::view(const Ctx&) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    return (h(text<"e"> | font(std::round(size * 0.5f)) | bold | fg(face::fg_on_accent)) | mayag::dsl::size(size, size) | center |
            radius(corner(std::round(size * 0.29f))) | linear_gradient(Rgb_(face::fg_accent), Rgb_(face::fl_function)) |
            when(lifted, elevation(mayag::var::depth(10))) | role(mayag::a11y::Role::image) | label("eemacs"))
        .build();
}

Node IconTile::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    return (h(node(mayag::dsl::icon(c, icon, glyph, Rgb_(ink)))) | mayag::dsl::size(size, size) | center |
            mayag::dsl::radius(corner(radius)) | bg(face::fade(ink, 0.13f)))
        .build();
}

} // namespace eemacs::gui
