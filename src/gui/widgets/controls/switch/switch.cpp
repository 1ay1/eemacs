#include <eemacs/gui/widgets/controls/switch/switch.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Switch::view(const Ctx&) const {
    using namespace mayag::dsl;
    auto body = z(box() | size(kWidth, kHeight) | radius(10) |
                      bg(on ? face::fg_accent : face::fade(face::fg_default, 0.16f)),
                  box() | size(16, 16) | radius(8) | bg(on ? face::fg_on_accent : face::fg_dim) |
                      elevation(mayag::var::depth(2)) | absolute(on ? 18.0f : 2.0f, 2.0f))
                | size(kWidth, kHeight);
    return label.empty() ? std::move(body).build()
                         : (std::move(body) | role(mayag::a11y::Role::button) | mayag::dsl::label(label)).build();
}

} // namespace eemacs::gui
