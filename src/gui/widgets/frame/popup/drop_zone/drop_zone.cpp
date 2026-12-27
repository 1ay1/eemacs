#include <eemacs/gui/widgets/frame/popup/drop_zone/drop_zone.hpp>

#include <algorithm>
#include <cmath>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

DropZone::Where DropZone::where_at(const mayag::Rect& pane, mayag::Vec2 p, float tab_h) noexcept {
    if (p.y < pane.origin.y + tab_h) return Where::strip;
    const float w = std::max(1.0f, pane.size.x), h = std::max(1.0f, pane.size.y - tab_h);
    const float fx = (p.x - pane.origin.x) / w, fy = (p.y - pane.origin.y - tab_h) / h;
    const float left = fx, right = 1 - fx, above = fy, below = 1 - fy;
    const float least = std::min({left, right, above, below});
    if (least >= kEdge) return Where::centre;
    return least == left ? Where::left : least == right ? Where::right : least == above ? Where::above : Where::below;
}

mayag::Rect DropZone::area(const mayag::Rect& pane, Where where, float tab_h, float mark_x) noexcept {
    const mayag::Vec2 o = pane.origin, s = pane.size;
    switch (where) {
        case Where::left:   return {o, {std::floor(s.x / 2), s.y}};
        case Where::right:  return {{o.x + std::ceil(s.x / 2), o.y}, {std::floor(s.x / 2), s.y}};
        case Where::above:  return {o, {s.x, std::floor(s.y / 2)}};
        case Where::below:  return {{o.x, o.y + std::ceil(s.y / 2)}, {s.x, std::floor(s.y / 2)}};
        case Where::strip:  return {{std::clamp(mark_x - kMark / 2, o.x, o.x + std::max(0.0f, s.x - kMark)), o.y + 4}, {kMark, std::max(0.0f, tab_h - 8)}};
        case Where::centre: break;
    }
    return pane;
}

std::string_view DropZone::side(Where where) noexcept {
    switch (where) {
        case Where::left:  return "left";
        case Where::right: return "right";
        case Where::above: return "above";
        case Where::below: return "below";
        case Where::centre: case Where::strip: break;
    }
    return "";
}

Node DropZone::view(const Ctx&) const {
    using namespace mayag::dsl;
    if (where == Where::strip)
        return (box() | mayag::dsl::size(size.x, size.y) | radius(corner(1.5f)) | bg(face::fg_accent)).build();
    // (inset a little, so the pane's own edges stay drawn around it)
    return (h(box() | grow() | height(mayag::pct(100)) | radius(corner(6)) | bg(face::fade(face::fg_accent, 0.14f)) |
              border(1.5f, face::fade(face::fg_accent, 0.75f)))
            | mayag::dsl::size(size.x, size.y) | pad(3))
        .build();
}

} // namespace eemacs::gui
