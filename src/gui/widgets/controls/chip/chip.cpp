#include <eemacs/gui/widgets/controls/chip/chip.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node Chip::view(const Ctx&, Node content) const {
    using namespace mayag::dsl;
    auto b = h(node(std::move(content))) | pad(pad_y, pad_x) | align(mayag::Align::center) |
             when(height > 0, mayag::dsl::height(height)) | sheet::chip | mayag::dsl::selected(selected) |
             when(!tip.empty(), tooltip(tip, keys)) |
             when(!label.empty(), mayag::dsl::role(role)) | when(!label.empty(), mayag::dsl::label(label));
    return target ? (std::move(b) | on(*target)).build() : std::move(b).build();
}

} // namespace eemacs::gui
