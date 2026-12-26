#include <eemacs/gui/widgets/controls/toggle_chip/toggle_chip.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node ToggleChip::view(const Ctx&) const {
    using namespace mayag::dsl;
    return (h(text_owned(face) | font(look.ui_small) | semibold | fg(on ? face::fg_accent : face::fg_dim)) | size(24, 22) | center |
            sheet::icon_button | selected(on) | checked(on) | tooltip(tip, keys) | eemacs::gui::on(target) |
            role(mayag::a11y::Role::button) | label(tip))
        .build();
}

} // namespace eemacs::gui
