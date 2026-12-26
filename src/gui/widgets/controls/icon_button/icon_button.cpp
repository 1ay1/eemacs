#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node IconButton::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    auto b = h(node(mayag::dsl::icon(c, icon, glyph, Rgb_(enabled ? ink : face::fade(face::fg_default, 0.18f))))) |
             size(box.x, box.y) | center;
    if (named && !tip.empty()) b = std::move(b) | role(mayag::a11y::Role::button) | label(tip);
    if (!tip.empty()) b = std::move(b) | tooltip(tip, keys);
    // (naming a node and revealing it change the builder's type: each step is its own function)
    const auto washed = [&](auto&& x) -> Node {
        return enabled ? (std::forward<decltype(x)>(x) | sheet::icon_button).build() : std::forward<decltype(x)>(x).build();
    };
    const auto revealed = [&](auto&& x) -> Node {
        return rest ? washed(std::forward<decltype(x)>(x) | opacity(*rest) | group_hovered(opacity(1.0f)) | transition())
                    : washed(std::forward<decltype(x)>(x));
    };
    return target ? revealed(std::move(b) | on(*target)) : revealed(std::move(b));
}

} // namespace eemacs::gui
