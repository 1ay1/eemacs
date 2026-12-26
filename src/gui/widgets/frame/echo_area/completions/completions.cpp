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
    if (list.empty())   // nothing to list: said plainly, with what was looked for
        list.push_back((h(node(icon(c, Icon::search, 14, mayag::Color<mayag::Srgb>(face::fg_faint))),
                          text_owned(empty.empty() ? std::string("No match") : empty) | font(l.ui) | fg(face::fg_dim) | ellipsis | shrink() |
                              min_size(0, 0))
                        | gap(10) | height(l.row_h + 6) | pad(0, 10) | align(mayag::Align::center))
                           .build());

    // where the rows shown are in all of them
    const float track = static_cast<float>(std::max(1, shown)) * l.row_h;
    auto out = h(v_list(std::move(list), 1) | grow() | min_size(0, 0),
                 node(Thumb{.track = track, .shown = rows, .total = n, .offset = offset}.view(c)))
               | gap(6) | pad(0, 12, 8, 12) | role(mayag::a11y::Role::list) | label("completions");
    if (fixed_w > 0) return (std::move(out) | width(fixed_w)).build();
    return std::move(out).build();
}

} // namespace eemacs::gui
