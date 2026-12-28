#include <eemacs/gui/widgets/controls/input_caret/input_caret.hpp>

#include <algorithm>
#include <string_view>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node InputCaret::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const auto shown = [glow = l.caret_glow(c, l.typed)](auto mark) { return (std::move(mark) | opacity(glow)).build(); };
    if (l.caret == Look::Caret::bar)
        return shown(box() | mayag::dsl::size(2, height) | radius(corner(1)) | bg(face::cursor) | absolute(at.x, at.y));
    // as wide as the character it is on; past the last, as wide as a letter
    const float w = std::max(4.0f, l.advance(c, under.empty() ? std::string_view("n") : std::string_view(under), size, mono));
    if (l.caret == Look::Caret::underline)
        return shown(box() | mayag::dsl::size(w, 2) | radius(corner(1)) | bg(face::cursor) | absolute(at.x, at.y + height - 2));
    if (under.empty()) return shown(box() | mayag::dsl::size(w, height) | radius(corner(2)) | bg(face::cursor) | absolute(at.x, at.y));
    auto letter = text_owned(under) | font(size) | fg(face::bg_window) | line_height(height / std::max(size, 1.0f));
    Node on = mono ? (std::move(letter) | monospace | no_ligatures).build() : std::move(letter).build();
    return shown(h(node(std::move(on))) | mayag::dsl::size(w, height) | center | radius(corner(2)) | bg(face::cursor) | absolute(at.x, at.y));
}

} // namespace eemacs::gui
