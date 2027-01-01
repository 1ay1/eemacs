#include <eemacs/gui/widgets/frame/echo_area/completions/candidate/candidate.hpp>

#include <algorithm>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/widgets/controls/matched_text/matched_text.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>
#include <eemacs/gui/widgets/controls/key_chord/key_chord.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/theme_grid/theme_grid.hpp>

namespace eemacs::gui {

Node CandidateRow::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const Candidate& cand = candidate;
    std::vector<Node> cells;
    // the chosen one's accent bar slides in
    cells.push_back((box() | size(3, 16) | radius(corner(1.5f)) |
                     bg(selected ? face::fg_accent : face::fade(face::fg_accent, 0.0f)) | transition())
                        .build());
    float lead = 0;   // what leads the name is part of its column: the notes stay in line
    if (cand.depth > 0) {
        lead += 14.0f * static_cast<float>(cand.depth) + l.pad;
        cells.push_back((box() | size(14.0f * static_cast<float>(cand.depth), 1)).build());
    }
    if (!cand.file.empty()) {
        const bool dir = cand.file.ends_with('/');
        lead += 18 + l.pad;
        cells.push_back((h(node(dir ? icon(c, Icon::folder, 13, mayag::Color<mayag::Srgb>(face::fg_dim))
                                    : file_icon(c.theme, cand.file, 13).build())) | size(18, 18) | center).build());   // (a mark is 1.35 em: 17.6 px)
    } else if (!cand.kind.empty()) {
        lead += 18 + l.pad;
        cells.push_back(symbol_badge(l, cand.kind).view(c));
    }
    cells.push_back((h(node(MatchedText{.text = cand.text, .matches = &cand.matches, .size = l.ui + 0.5f, .base = face::fg_default, .hit = face::fg_accent}.view(c))) |
                     width(std::max(40.0f, text_w - lead)) | min_size(0, 0) | clip).build());
    if (!cand.annotation.empty())
        cells.push_back((text_owned(cand.annotation) | font(l.ui_small) | fg(selected ? face::soft : face::hush) | ellipsis | shrink()).build());
    cells.push_back(spacer().build());
    if (cand.keys) cells.push_back(Kbd{.look = l, .keys = *cand.keys}.view(c));
    return ListRow{.look = l, .target = target::Candidate{static_cast<std::uint16_t>(index)}, .gap = l.pad, .pad_l = 4,
                   .pad_r = l.pad, .selected = selected, .floats = true, .label = cand.text}
        .view(c, std::move(cells));
}

Node CandidateCard::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const Candidate& cand = candidate;
    constexpr float kMark = 18, kGap = 10, kIndent = 14;
    std::vector<Node> cells;
    float room = width - 2 * kGap;
    if (cand.depth > 0) {
        const float in = kIndent * static_cast<float>(cand.depth) - kGap;
        cells.push_back((box() | size(in, 1)).build());
        room -= in + kGap;
    }
    float mark_w = kMark;
    if (cand.theme) {
        const ThemeSwatch swatch{.theme = cand.theme};
        mark_w = swatch.width;
        cells.push_back(swatch.view(c));
    } else if (!cand.file.empty())
        cells.push_back((h(node(cand.file.ends_with('/') ? icon(c, Icon::folder, 14, Rgb_(face::soft)) : file_icon(c.theme, cand.file, 13).build())) |
                         size(kMark, kMark) | center).build());
    else if (!cand.kind.empty()) cells.push_back(symbol_badge(l, cand.kind).view(c));
    else if (cand.icon)
        cells.push_back((h(node(icon(c, *cand.icon, 15, Rgb_(selected ? face::fg_accent : face::hush)))) | size(kMark, kMark) | center).build());
    else mark_w = -kGap;
    room -= mark_w + kGap;

    const KeyChord keys{.look = l, .keys = cand.keys.value_or(""), .lit = selected};
    if (cand.keys) room -= keys.width(c) + kGap;
    // a long name leaves its note some room, and has all it needs up to there
    const float note_w = cand.annotation.empty() ? 0.0f : l.advance(c, cand.annotation, l.ui_small) + 2 * kGap + 2;   // (the spacer after it has a gap too)
    const float name_max = std::max(60.0f, room - std::min(note_w, room * 0.3f));
    cells.push_back((h(node(MatchedText{.text = cand.text, .matches = &cand.matches, .size = l.ui + 0.5f, .base = face::fg_default, .hit = face::fg_accent}.view(c))) |
                     max_size(name_max, 100) | min_size(0, 0) | clip).build());
    if (!cand.annotation.empty())
        cells.push_back((text_owned(cand.annotation) | font(l.ui_small) | fg(selected ? face::soft : face::hush) | ellipsis | shrink() | min_size(0, 0)).build());
    cells.push_back(spacer().build());
    if (cand.keys) cells.push_back(keys.view(c));
    return ListRow{.look = l, .target = target::Candidate{static_cast<std::uint16_t>(index)}, .height = l.sp(32), .gap = kGap,
                   .pad_l = kGap, .pad_r = kGap, .selected = selected, .floats = true, .label = cand.text}
        .view(c, std::move(cells));
}

Node CandidateGroup::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    if (height > 0)
        return (h(text_owned(title) | font(l.ui_small - 0.5f) | semibold | fg(face::hush) | ellipsis) | mayag::dsl::height(height) |
                pad(0, 10, 4, 10) | align(mayag::Align::end))
            .build();
    return (h(text_owned(title) | font(l.ui_small - 0.5f) | semibold | tracking(0.6f) | fg(face::fg_faint),
              node(Hairline{.grow = true}.view(c)))
            | gap(10) | pad(8, 12, 3, 14) | align(mayag::Align::center))
        .build();
}

} // namespace eemacs::gui
