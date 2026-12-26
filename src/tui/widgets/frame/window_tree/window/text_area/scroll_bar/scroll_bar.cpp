#include <eemacs/tui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

ScrollBar::Thumb ScrollBar::thumb(int total, int top, int rows) noexcept {
    if (rows <= 0) return {0, 0};
    if (total <= rows) return {0, rows};
    const int len = std::clamp(rows * rows / total, 1, rows);
    const int span = std::max(1, total - rows);
    const int beg = std::clamp((rows - len) * std::clamp(top, 0, span) / span, 0, rows - len);
    return {beg, len};
}

int ScrollBar::top_for(int y, int total, int rows) noexcept {
    if (total <= rows || rows <= 0) return 0;
    const Thumb t = thumb(total, 0, rows);
    const int travel = std::max(1, rows - t.len);
    const int pos = std::clamp(y - t.len / 2, 0, travel);
    return std::clamp(pos * (total - rows) / travel, 0, total - rows);
}

Element ScrollBar::view() const {
    const Thumb t = thumb(total, top, rows);
    const bool scrollable = total > rows;
    const bool hot = ix.hot(target::ScrollBar{window});

    // Marks are bucketed onto rows; the strongest-looking face wins. Search
    // matches come from the overlay index in one pass (never one per match).
    std::vector<std::optional<Face>> mark_at(static_cast<std::size_t>(std::max(rows, 0)));
    if (total > 0 && rows > 0) {
        std::vector<eemacs::core::Overlays::Bucket> buckets;
        overlays.density(total, rows, buckets);
        for (std::size_t r = 0; r < buckets.size(); ++r)
            if (buckets[r].search > 0) mark_at[r] = Face::scroll_bar_mark;
        for (const auto& m : marks) {
            const int r = std::clamp(m.line * rows / std::max(total, 1), 0, rows - 1);
            auto& slot = mark_at[static_cast<std::size_t>(r)];
            if (!slot || *slot == Face::scroll_bar_mark || m.face == Face::fringe_error) slot = m.face;
        }
    }

    std::vector<Element> cells;
    cells.reserve(static_cast<std::size_t>(rows));
    for (int r = 0; r < rows; ++r) {
        Runs cell;
        const bool in_thumb = scrollable && r >= t.beg && r < t.beg + t.len;
        const auto& mk = mark_at[static_cast<std::size_t>(r)];
        if (in_thumb)
            cell.add("\u2590", hot ? Face::scroll_bar_thumb_hot : Face::scroll_bar_thumb);   // ▐
        else if (mk)
            cell.add("\u2590", *mk);
        else if (scrollable)
            cell.add("\u2595", Face::scroll_bar_track);   // ▕
        else
            cell.pad(1);
        cells.push_back(std::move(cell).element());
    }
    using namespace maya::dsl;
    return (v(std::move(cells)) | width(1) | region(target::ScrollBar{window})).build();
}

} // namespace eemacs::tui
