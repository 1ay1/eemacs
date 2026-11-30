#include <eemacs/gui/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

#include <algorithm>

#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

struct Thumb { float y = 0, h = 0; bool shown = false; };

[[nodiscard]] Thumb thumb(const mayag::ScrollState& s) noexcept {
    const float vh = s.viewport.y, ch = s.content.y;
    if (vh <= 0 || ch <= vh + 0.5f) return {};
    const float h = std::max(24.0f, vh * vh / ch);
    const float travel = vh - h;
    const float max = std::max(1.0f, s.max_offset.y);
    return {travel * std::clamp(s.offset.y / max, 0.0f, 1.0f), h, true};
}

} // namespace

float ScrollBar::offset_for(const mayag::ScrollState& s, float y) noexcept {
    const Thumb t = thumb(s);
    if (!t.shown) return 0;
    const float travel = std::max(1.0f, s.viewport.y - t.h);
    return std::clamp((y - t.h / 2) / travel, 0.0f, 1.0f) * s.max_offset.y;
}

Node ScrollBar::view(const Ctx&) const {
    using namespace mayag::dsl;
    std::vector<Node> layers;
    const float vh = scroll && scroll->viewport.y > 0 ? scroll->viewport.y : height_px;

    // overview ruler: ticks scaled to the whole file
    const auto tick = [&](int line, mayag::var::Token tok, float x, float w) {
        if (total_lines <= 0 || vh <= 0) return;
        const float y = std::clamp(static_cast<float>(line) / static_cast<float>(total_lines) * vh, 0.0f, vh - 3);
        layers.push_back((box() | size(w, 3) | radius(corner(1.5f)) | bg(tok) | absolute(x, y)).build());
    };
    if (decorations)
        for (const auto& d : *decorations)
            tick(d.range.beg.line, d.kind == Highlight::match ? face::match : face::fade(face::fg_warning, 0.7f), 2, 4);
    if (diagnostics)
        for (const auto& d : *diagnostics)
            tick(d.range.beg.line,
                 d.severity == Severity::error ? face::fg_error
                 : d.severity == Severity::warning ? face::fg_warning : face::fg_info,
                 7, 4);

    if (scroll) {
        const Thumb t = thumb(*scroll);
        if (t.shown)
            layers.push_back((box() | size(6, t.h) | radius(corner(3)) | bg(face::fade(face::fg_default, 0.18f)) |
                              group_hovered(bg(face::fade(face::fg_default, 0.38f))) | transition() |
                              absolute(3, t.y))
                                 .build());
    }
    return (h_list(std::move(layers)) | size(kWidth, std::max(1.0f, vh)) | clip |
            group() | cursor(mayag::CursorShape::arrow) | on(target::ScrollBar{window}) |
            role(mayag::a11y::Role::slider) | label("scroll bar"))
        .build();
}

} // namespace eemacs::gui
