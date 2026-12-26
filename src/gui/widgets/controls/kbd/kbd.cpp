#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node Kbd::view(const Ctx&) const {
    using namespace mayag::dsl;
    auto word = text_owned(keys) | font(size > 0 ? size : look.ui_small) | fg(ink);
    if (mono) word = std::move(word) | monospace;
    if (strong) word = std::move(word) | semibold;
    auto cap = h(node(std::move(word).build())) | sheet::kbd;
    return min_w > 0 ? (std::move(cap) | min_size(min_w, 0) | center).build() : std::move(cap).build();
}

} // namespace eemacs::gui
