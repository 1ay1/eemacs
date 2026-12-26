#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>

namespace eemacs::gui {

Node Hairline::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (down) return (box() | width(1) | when(length > 0, height(length)) | bg(ink)).build();
    if (fill) return (box() | height(1) | width(mayag::pct(100)) | bg(ink)).build();
    if (length > 0) return (box() | height(1) | width(length) | bg(ink)).build();
    return (box() | height(1) | when(grow, mayag::dsl::grow()) | bg(ink)).build();
}

} // namespace eemacs::gui
