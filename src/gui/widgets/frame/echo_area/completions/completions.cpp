#include <eemacs/gui/widgets/frame/echo_area/completions/completions.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>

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
    const bool card = fixed_w > 0;
    const auto nothing = [&](float hgt) {   // nothing to list: said plainly, with what was looked for
        return (h(node(icon(c, Icon::search, 14, mayag::Color<mayag::Srgb>(face::hush))),
                  text_owned(empty.empty() ? std::string("No match") : empty) | font(l.ui) | fg(face::soft) | ellipsis | shrink() |
                      min_size(0, 0))
                | gap(10) | height(hgt) | pad(0, 10) | align(mayag::Align::center))
            .build();
    };

    if (card) {
        // the palette's: rows and headings of known heights, in a box that never grows past
        // `max_h`; a heading more than there is room for scrolls away as the selection goes down
        const float row_h = l.sp(32), head_h = l.sp(28), between = 1, side = 8, thumb = 4;
        const float inner = fixed_w - 2 * side - thumb - 2;
        const int from = std::max(0, offset), to = std::min(have, from + rows);
        const auto headed = [&](int i) { return at(i).group && (i == from || at(i - 1).group != at(i).group); };
        float all = 0, sel_end = 0;
        for (int i = from; i < to; ++i) {
            all += (headed(i) ? head_h + between : 0.0f) + row_h + between;
            if (i == selected) sel_end = all - between;
        }
        all = std::max(0.0f, all - between);
        const float full = static_cast<float>(rows) * (row_h + between) - between;
        const float room = max_h > 0 ? std::min(max_h, full) : full;
        if (from >= to)
            return (h(node(nothing(row_h + 6))) | pad(6, side) | width(fixed_w) | when(steady, height(room + 12)) | align(mayag::Align::start)).build();
        const float view_h = steady ? room : std::min(all, room);
        const float up = std::max(0.0f, sel_end - view_h);
        // (what would show only a sliver of itself at the foot is left out)
        const float foot = up + view_h - row_h * 0.45f;
        std::vector<Node> list;
        float y = 0;
        for (int i = from; i < to; ++i) {
            if (headed(i)) {
                if (y > foot) break;
                list.push_back(CandidateGroup{.look = l, .title = *at(i).group, .height = head_h}.view(c));
                y += head_h + between;
            }
            if (y > foot) break;
            list.push_back(CandidateCard{.look = l, .index = i, .candidate = at(i), .selected = i == selected, .width = inner}.view(c));
            y += row_h + between;
        }
        Node col = (v_list(std::move(list), between) | width(inner) | absolute(0, -up)).build();
        return (h(z(node(std::move(col))) | size(inner, view_h) | clip,
                  node(Thumb{.track = view_h, .shown = rows, .total = n, .offset = offset, .width = thumb}.view(c)))
                | gap(4) | pad(6, side - 2, 6, side) | width(fixed_w) | role(mayag::a11y::Role::list) | label("completions"))
            .build();
    }

    // marginalia column: after the widest candidate shown
    float text_w = 120;
    for (int i = std::max(offset, base); i < std::min(have, offset + rows); ++i) {
        const Candidate& k = at(i);
        const float lead = (k.depth > 0 ? 14.0f * static_cast<float>(k.depth) + l.pad : 0.0f) +
                           (!k.file.empty() ? 18 + l.pad : !k.kind.empty() ? 18 + l.pad : 0.0f);
        text_w = std::max(text_w, lead + l.advance(c, k.text, l.ui + 0.5f));
    }
    text_w = std::min(text_w + 28, 420.0f);

    std::vector<Node> list;
    const std::string* prev_group = nullptr;
    int shown = 0;
    for (int i = std::max(0, offset); i < have && shown < rows; ++i, ++shown) {
        const auto& cand = at(i);
        if (cand.group && (!prev_group || *prev_group != *cand.group))
            list.push_back(CandidateGroup{.look = l, .title = *cand.group}.view(c));
        prev_group = cand.group ? &*cand.group : nullptr;
        list.push_back(CandidateRow{.look = l, .index = i, .candidate = cand, .selected = i == selected, .text_w = text_w}.view(c));
    }
    if (list.empty()) list.push_back(nothing(l.row_h + 6));

    // where the rows shown are in all of them
    const float track = static_cast<float>(std::max(1, shown)) * l.row_h;
    return (h(v_list(std::move(list), 1) | grow() | min_size(0, 0),
              node(Thumb{.track = track, .shown = rows, .total = n, .offset = offset}.view(c)))
            | gap(6) | pad(0, 12, 8, 12) | role(mayag::a11y::Role::list) | label("completions"))
        .build();
}

} // namespace eemacs::gui
