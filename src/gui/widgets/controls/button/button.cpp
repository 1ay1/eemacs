#include <eemacs/gui/widgets/controls/button/button.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node Button::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const auto ink = primary ? face::fg_on_accent : face::fg_default;
    std::vector<Node> cells;
    if (icon) cells.push_back(mayag::dsl::icon(c, *icon, 13, Rgb_(ink)));
    cells.push_back((text_owned(text) | font(l.ui) | semibold | fg(ink) | ellipsis | shrink() | min_size(0, 0)).build());
    auto b = h_list(std::move(cells), l.gap) | mayag::dsl::height(height > 0 ? height : l.control_h + 2) | pad(0, l.pad) | center |
             min_size(0, 0) | when(grow, mayag::dsl::grow()) | when(grow, shrink()) | disabled(!enabled) |
             when(!tip.empty(), tooltip(tip, keys)) | role(mayag::a11y::Role::button) | label(text);
    if (!enabled) return primary ? (std::move(b) | sheet::button_primary).build() : (std::move(b) | sheet::button).build();
    return primary ? (std::move(b) | sheet::button_primary | on(target)).build() : (std::move(b) | sheet::button | on(target)).build();
}

} // namespace eemacs::gui
