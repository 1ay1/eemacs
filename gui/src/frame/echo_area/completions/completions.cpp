#include <eemacs/gui/frame/echo_area/completions/completions.hpp>

#include <algorithm>

#include <eemacs/gui/core/matched.hpp>
#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node Completions::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    // `total` set: `candidates` is only the rows on screen, the first of them
    // number `offset` (the engine sends a window, not 3000 commands)
    const bool windowed = total > 0;
    const int n = windowed ? total : static_cast<int>(candidates.size());
    const int base = windowed ? offset : 0;   // index of candidates[0]
    const auto at = [&](int i) -> const Candidate& { return candidates[static_cast<std::size_t>(i - base)]; };
    const int have = base + static_cast<int>(candidates.size());

    // marginalia column: after the widest candidate shown
    float text_w = 120;
    for (int i = offset; i < std::min(have, offset + rows); ++i)
        text_w = std::max(text_w, l.advance(c, at(i).text, l.ui + 0.5f));
    text_w = std::min(text_w + 28, 420.0f);

    std::vector<Node> list;
    const std::string* prev_group = nullptr;
    int shown = 0;
    for (int i = std::max(0, offset); i < have && shown < rows; ++i, ++shown) {
        const auto& cand = at(i);
        if (cand.group && (!prev_group || *prev_group != *cand.group)) {
            list.push_back((h(text_owned(*cand.group) | font(l.ui_small - 0.5f) | semibold | tracking(0.6f) |
                                  fg(face::fg_faint),
                              box() | height(1) | grow() | bg(face::line_border))
                            | gap(10) | pad(8, 12, 3, 14) | align(mayag::Align::center)).build());
        }
        prev_group = cand.group ? &*cand.group : nullptr;
        const bool sel = i == selected;

        std::vector<Node> cells;
        cells.push_back((box() | size(3, 16) | radius(corner(1.5f)) | bg(sel ? face::fg_accent : face::fade(face::fg_accent, 0.0f)))
                            .build());
        cells.push_back((h(node(matched_text(cand.text, cand.matches, l.ui + 0.5f, face::fg_default, face::fg_accent))) |
                         width(text_w) | min_size(0, 0) | clip).build());
        if (!cand.annotation.empty())
            cells.push_back((text_owned(cand.annotation) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | shrink())
                                .build());
        cells.push_back(spacer().build());
        if (cand.keys)
            cells.push_back((h(text_owned(*cand.keys) | font(l.ui_small) | monospace | fg(face::fg_dim)) | sheet::kbd)
                                .build());
        auto row = h_list(std::move(cells), 10) | height(l.row_h) | pad(0, 10, 0, 4) | align(mayag::Align::center) |
                   sheet::row | on(target::Candidate{static_cast<std::uint16_t>(i)}) |
                   role(mayag::a11y::Role::list_item) | label(cand.text);
        list.push_back(sel ? (std::move(row) | bg(face::bg_selected) | mayag::dsl::selected(true)).build()
                           : std::move(row).build());
    }
    if (list.empty())
        list.push_back((text<"No match"> | font(l.ui) | italic | fg(face::fg_faint) | pad(6, 16)).build());

    // scroll thumb
    std::vector<Node> bar;
    const float track = static_cast<float>(std::max(1, shown)) * l.row_h;
    if (n > rows) {
        const float th = std::max(18.0f, track * static_cast<float>(rows) / static_cast<float>(n));
        const float ty = (track - th) * static_cast<float>(offset) / static_cast<float>(std::max(1, n - rows));
        bar.push_back((box() | size(4, th) | radius(corner(2)) | bg(face::fade(face::fg_default, 0.22f)) | absolute(0, ty)).build());
    }
    auto out = h(v_list(std::move(list), 1) | grow() | min_size(0, 0),
                 h_list(std::move(bar)) | size(4, track))
               | gap(6) | pad(0, 12, 8, 12) | role(mayag::a11y::Role::list) | label("completions");
    if (fixed_w > 0) return (std::move(out) | width(fixed_w)).build();
    return std::move(out).build();
}

} // namespace eemacs::gui
