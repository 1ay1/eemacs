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

    // overview ruler: ticks scaled to the whole file, bucketed by pixel row
    // (a tick is 3 px tall), so 50,000 matches draw as at most vh/3 ticks per
    // lane; one pass over the marks, never one node per mark
    if (total_lines > 0 && vh > 0) {
        const int rows = std::max(1, static_cast<int>(vh / 3.0f));
        struct Lane { std::uint8_t search = 0, match = 0, problem = 0; };   // problem: 1 note, 2 warning, 3 error
        std::vector<Lane> lanes(static_cast<std::size_t>(rows));
        const auto row_of = [&](int line) {
            return static_cast<std::size_t>(std::clamp(static_cast<long long>(line) * rows / total_lines, 0LL,
                                                       static_cast<long long>(rows - 1)));
        };
        if (decorations) {
            std::vector<eemacs::core::Overlays::Bucket> buckets;
            decorations->density(total_lines, rows, buckets);
            for (std::size_t r = 0; r < buckets.size(); ++r)
                if (buckets[r].search) lanes[r].search = 1;
        }
        if (diagnostics)
            for (const auto& d : *diagnostics) {
                Lane& l = lanes[row_of(d.range.beg.line)];
                const std::uint8_t r = d.severity == Severity::error ? 3 : d.severity == Severity::warning ? 2 : 1;
                l.problem = std::max(l.problem, r);
            }
        const auto tick = [&](int row, mayag::var::Token tok, float x) {
            const float y = std::min(static_cast<float>(row) * vh / static_cast<float>(rows), vh - 3);
            layers.push_back((box() | size(4, 3) | radius(corner(1.5f)) | bg(tok) | absolute(x, y)).build());
        };
        for (int r = 0; r < rows; ++r) {
            const Lane& l = lanes[static_cast<std::size_t>(r)];
            if (l.match) tick(r, face::match, 2);
            else if (l.search) tick(r, face::fade(face::fg_warning, 0.7f), 2);
            if (l.problem)
                tick(r, l.problem == 3 ? face::fg_error : l.problem == 2 ? face::fg_warning : face::fg_info, 7);
        }
    }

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
