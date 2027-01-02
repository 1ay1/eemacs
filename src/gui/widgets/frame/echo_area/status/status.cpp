#include <eemacs/gui/widgets/frame/echo_area/status/status.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node Status::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const FrameStatus& s = status;
    // Each part with how wide it will be and how much it is needed: a narrow
    // window (a third of a tiled screen) keeps the ones that matter most and
    // drops the rest whole, instead of cutting the last one in half.
    struct Seg { Node node; float w; int need; };
    std::vector<Seg> segs;
    constexpr float kIcon = 13.0f, kGap = 2.0f;
    const Chip chip{};
    const auto wide = [&](std::string_view t) { return l.advance(c, t, l.ui_small); };
    const auto seg = [&](ModeSeg which, Node content, std::string_view tip, float w, int need) {
        segs.push_back({Chip{.look = l, .target = target::ModeLineSeg{s.window, which}, .tip = std::string(tip),
                             .height = l.echo_h - 8}.view(c, std::move(content)),
                        w + 2.0f * chip.pad_x, need});
    };
    const auto counted = [&](Icon i, mayag::var::Token ink, int n) {
        return IconText{.look = l, .icon = i, .text = std::to_string(n), .icon_ink = ink, .gap = 4}.view(c);
    };
    const auto& d = s.buffer.diagnostics;
    if (!s.page && s.problems) {
        if (d.any()) {
            std::vector<Node> parts;
            float w = -8.0f;
            const auto part = [&](Icon i, mayag::var::Token ink, int n) {
                parts.push_back(counted(i, ink, n));
                w += 8.0f + kIcon + 4.0f + wide(std::to_string(n));
            };
            if (d.errors) part(Icon::circle_x, face::fg_error, d.errors);
            if (d.warnings) part(Icon::triangle_alert, face::fg_warning, d.warnings);
            if (d.notes) part(Icon::info, face::fg_info, d.notes);
            seg(ModeSeg::diagnostics, h_list(std::move(parts), 8).build(), "Problems in this file \u2014 click to list them", w, 5);
        } else {
            seg(ModeSeg::diagnostics,
                IconText{.look = l, .icon = Icon::check, .text = "No problems", .icon_ink = face::fg_success}.view(c),
                "No errors or warnings in this file", kIcon + 5.0f + wide("No problems"), 1);
        }
    }
    if (!s.page && s.position) {
        const std::string place = "Ln " + std::to_string(s.point.line + 1) + ", Col " + std::to_string(s.point.col + 1);
        // what is selected, as every editor says it: "(3 lines, 120 selected)"
        std::string more;
        if (s.more_cursors > 0) more = " (" + std::to_string(s.more_cursors + 1) + " cursors)";
        else if (s.sel_lines > 1) more = " (" + std::to_string(s.sel_lines) + " lines, " + std::to_string(s.sel_chars) + " selected)";
        else if (s.sel_chars > 0) more = " (" + std::to_string(s.sel_chars) + " selected)";
        // (the count goes before the place does)
        const bool counted_fits = room <= 0.0f || more.empty() || wide(place + more) + 2.0f * chip.pad_x <= room * 0.5f;
        std::string at = counted_fits ? place + more : place;
        const float w = wide(at);
        seg(ModeSeg::position,
            (text_owned(std::move(at)) |
             font(l.ui_small) | fg(face::fg_dim)).build(),
            "Line and column \u2014 click to go to a line", w, 6);
    }
    if (!s.note.empty())
        segs.push_back({(h(text_owned(s.note) | font(l.ui_small) | fg(face::fg_dim)) | pad(0, chip.pad_x) | align(mayag::Align::center)).build(),
                        wide(s.note) + 2.0f * chip.pad_x, 5});
    if (s.buffer.vc_branch && s.branch)
        seg(ModeSeg::vc,
            IconText{.look = l, .icon = Icon::git_branch, .text = *s.buffer.vc_branch, .icon_ink = face::fg_success}.view(c),
            "Git branch \u2014 click for commit, push, pull", kIcon + 5.0f + wide(*s.buffer.vc_branch), 3);
    // (said when it isn't what every file is in)
    if (const std::string in = plain_encoding(s.buffer); !s.page && s.language && !in.empty())
        seg(ModeSeg::encoding, (text_owned(in) | font(l.ui_small) | fg(face::fg_dim)).build(),
            "What this file is written in \u2014 click to change it", wide(in), 2);
    if (!s.page && s.language)
        seg(ModeSeg::major_mode,
            (text_owned(s.buffer.major_mode) | font(l.ui_small) | semibold | fg(face::fg_accent)).build(),
            "Language \u2014 click to choose another", wide(s.buffer.major_mode) * 1.06f, 4);
    if (s.buffer.modified && !s.page)
        seg(ModeSeg::state,
            (h(node(Dot{}.view(c)), text<"Unsaved"> | font(l.ui_small) | fg(face::fg_dim)) | gap(5) | align(mayag::Align::center)).build(),
            "Unsaved changes \u2014 click to save", 12.0f + wide("Unsaved"), 2);   // (its tab says so too)
    if (room > 0.0f) {
        const auto total = [&] {
            float w = 0;
            for (const auto& g : segs) w += g.w + kGap;
            return w;
        };
        while (segs.size() > 1 && total() > room)
            segs.erase(std::min_element(segs.begin(), segs.end(), [](const Seg& a, const Seg& b) { return a.need < b.need; }));
    }
    std::vector<Node> out;
    out.reserve(segs.size());
    for (auto& g : segs) out.push_back(std::move(g.node));
    return (h_list(std::move(out), kGap) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
