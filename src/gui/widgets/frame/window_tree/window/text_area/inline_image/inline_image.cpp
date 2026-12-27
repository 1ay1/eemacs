#include <eemacs/gui/widgets/frame/window_tree/window/text_area/inline_image/inline_image.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node InlineImage::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (handle) return (image(handle) | mayag::dsl::size(size.x, size.y) | absolute(at.x, at.y)).build();
    return (box() | mayag::dsl::size(size.x, size.y) | radius(corner(3)) | bg(face::fade(face::fg_default, 0.06f)) |
            absolute(at.x, at.y)).build();
}

} // namespace eemacs::gui
