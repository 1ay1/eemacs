#include <eemacs/gui/widgets/frame/window_tree/window/text_area/selection/selection.hpp>

#include <algorithm>
#include <cmath>

namespace eemacs::gui {

Node Selection::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const float lh = look.line_h;
    // Every edge sits on the device grid. A cell is 8.4 px, so a row ended
    // between two pixels: its edge was soft, and an inside corner (the ground
    // drawn over a square of the selection) let a line of it through.
    const float dpi = c.dpi_scale > 0 ? c.dpi_scale : 1.0f;
    const auto snap = [&](float v) { return std::round(v * dpi) / dpi; };
    const float r = std::max(0.0f, snap(corner(radius)));
    constexpr float kEps = 0.5f;
    std::vector<Span> rows;   // the spans, on whole pixels
    rows.reserve(spans.size());
    for (const Span& s : spans) {
        const float x = snap(s.x), right = snap(s.x + s.w);
        rows.push_back({x, s.y, std::max(1.0f / dpi, right - x)});
    }
    std::vector<Node> boxes;
    // rows that touch are one shape; a gap (a folded line, a hidden row) starts another
    const auto joined = [&](std::size_t a, std::size_t b) { return std::abs(rows[a].y + lh - rows[b].y) < kEps; };
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Span& s = rows[i];
        const Span* up = i > 0 && joined(i - 1, i) ? &rows[i - 1] : nullptr;
        const Span* dn = i + 1 < rows.size() && joined(i, i + 1) ? &rows[i + 1] : nullptr;
        const float right = s.x + s.w;
        // a corner is the shape's own (rounded) unless the row beyond it covers it
        const auto covers = [&](const Span* o, float x) { return o && o->x <= x + kEps && o->x + o->w >= x - kEps; };
        const float tl = covers(up, s.x) ? 0.0f : r, tr = covers(up, right) ? 0.0f : r;
        const float bl = covers(dn, s.x) ? 0.0f : r, br = covers(dn, right) ? 0.0f : r;
        boxes.push_back((box() | size(s.w, lh) | mayag::dsl::radius(tl, tr, br, bl) | bg(ink) | absolute(s.x, s.y)).build());
    }
    // inside corners: where a row runs on past its neighbour's end (or begins
    // before its start), the step between them is eased with the same curve:
    // a square of the selection, and over it the ground with one round corner
    const auto ease = [&](float x, float y, float row_y, float tl, float tr, float br_, float bl) {
        boxes.push_back((box() | size(r, r) | bg(ink) | absolute(x, y)).build());
        boxes.push_back((box() | size(r, r) | mayag::dsl::radius(tl, tr, br_, bl) |
                         bg(std::abs(row_y - lit_y) < kEps ? lit : ground) | absolute(x, y)).build());
    };
    if (r >= 2.0f)
        for (std::size_t i = 0; i + 1 < rows.size(); ++i) {
            if (!joined(i, i + 1)) continue;
            const Span& a = rows[i];
            const Span& b = rows[i + 1];
            const float ar = a.x + a.w, br = b.x + b.w;
            if (br - ar >= 2 * r) ease(ar, a.y + lh - r, a.y, 0, 0, 0, r);          // the lower row ends further right
            else if (ar - br >= 2 * r) ease(br, b.y, b.y, r, 0, 0, 0);              // the upper row does
            if (a.x - b.x >= 2 * r) ease(a.x - r, a.y + lh - r, a.y, 0, 0, r, 0);   // the lower row begins further left
            else if (b.x - a.x >= 2 * r) ease(b.x - r, b.y, b.y, 0, r, 0, 0);       // the upper row does
        }
    return (h_list(std::move(boxes)) | size(std::max(1.0f, area.x), std::max(1.0f, area.y)) | absolute(0, 0)).build();
}

} // namespace eemacs::gui
