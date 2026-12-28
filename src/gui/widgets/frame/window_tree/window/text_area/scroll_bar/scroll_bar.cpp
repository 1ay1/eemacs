#include <eemacs/gui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

#include <algorithm>

#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

struct Thumb { float y = 0, h = 0; bool shown = false; };

/// The thumb for a view `vh` px tall showing `rows` of `lines` lines, at
/// `progress` (0..1) through the file. Computed in lines, so it's right for
/// a file of any length.
[[nodiscard]] Thumb thumb(float vh, double rows, int lines, double progress) noexcept {
    if (vh <= 0 || lines <= 0 || rows >= lines) return {};
    const float h = std::max(24.0f, static_cast<float>(vh * rows / lines));
    return {static_cast<float>((vh - h) * progress), h, true};
}

} // namespace

double ScrollBar::progress_for(float y) const noexcept {
    const Thumb t = thumb(height_px, rows(), total_lines, 0);
    if (!t.shown) return 0;
    const float travel = std::max(1.0f, height_px - t.h);
    return std::clamp(static_cast<double>((y - t.h / 2) / travel), 0.0, 1.0);
}

float ScrollBar::grip(float y) const noexcept {
    const Thumb t = thumb(height_px, rows(), total_lines, progress);
    return t.shown && y >= t.y && y <= t.y + t.h ? y - (t.y + t.h / 2) : 0.0f;
}

double ScrollBar::rows() const noexcept {
    return look.line_h > 0 ? static_cast<double>(height_px) / look.line_h : 0.0;
}

Node ScrollBar::view(const Ctx&) const {
    using namespace mayag::dsl;
    std::vector<Node> layers;
    const float vh = height_px;

    // overview ruler: ticks scaled to the whole file, bucketed by pixel row
    // (a tick is 3 px tall), so 50,000 matches draw as at most vh/3 ticks per
    // lane; one pass over the marks, never one node per mark
    if (total_lines > 0 && vh > 0) {
        const int rows = std::max(1, static_cast<int>(vh / 3.0f));
        struct Lane { std::uint8_t search = 0, match = 0, problem = 0, change = 0; };   // change: 1 added, 2 modified, 3 removed   // problem: 1 note, 2 warning, 3 error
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
        if (changes)
            for (const auto& f : *changes) {
                if (f.mark == FringeMark::breakpoint) continue;
                Lane& l = lanes[row_of(f.line)];
                l.change = std::max<std::uint8_t>(l.change, f.mark == FringeMark::removed ? 3 : f.mark == FringeMark::modified ? 2 : 1);
            }
        const auto tick = [&](int row, mayag::var::Token tok, float x) {
            const float y = std::min(static_cast<float>(row) * vh / static_cast<float>(rows), vh - 3);
            layers.push_back((box() | size(4, 3) | radius(corner(1.5f)) | bg(tok) | absolute(x, y)).build());
        };
        for (int r = 0; r < rows; ++r) {
            const Lane& l = lanes[static_cast<std::size_t>(r)];
            if (l.change) {   // a thin strip at the bar's left edge, runs joining up
                const float y = std::min(static_cast<float>(r) * vh / static_cast<float>(rows), vh - 3);
                layers.push_back((box() | size(2, 3) | bg(l.change == 3 ? face::git_removed : l.change == 2 ? face::git_modified : face::git_added) |
                                  absolute(0, y)).build());
            }
            if (l.match) tick(r, face::match, 2);
            else if (l.search) tick(r, face::fade(face::fg_warning, 0.7f), 2);
            if (l.problem)
                tick(r, l.problem == 3 ? face::fg_error : l.problem == 2 ? face::fg_warning : face::fg_info, 7);
        }
    }

    {
        const Thumb t = thumb(vh, rows(), total_lines, progress);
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
