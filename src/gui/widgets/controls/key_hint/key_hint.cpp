#include <eemacs/gui/widgets/controls/key_hint/key_hint.hpp>

#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>

namespace eemacs::gui {

Node KeyHint::view(const Ctx& c) const {
    using namespace mayag::dsl;
    return (h(node(Kbd{.look = look, .keys = keys, .size = mono ? look.ui_small : look.ui_small - 0.5f, .mono = mono}.view(c)),
              text_owned(does) | font(look.ui_small) | fg(face::fg_faint))
            | gap(6) | align(mayag::Align::center))
        .build();
}

} // namespace eemacs::gui
