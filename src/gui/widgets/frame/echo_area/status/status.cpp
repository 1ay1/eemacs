#include <eemacs/gui/widgets/frame/echo_area/status/status.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node Status::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const FrameStatus& s = status;
    std::vector<Node> segs;
    const auto seg = [&](ModeSeg which, Node content, std::string_view tip) {
        segs.push_back(Chip{.look = l, .target = target::ModeLineSeg{s.window, which}, .tip = std::string(tip),
                            .height = l.echo_h - 8}.view(c, std::move(content)));
    };
    const auto counted = [&](Icon i, mayag::var::Token ink, int n) {
        return IconText{.look = l, .icon = i, .text = std::to_string(n), .icon_ink = ink, .gap = 4}.view(c);
    };
    const auto& d = s.buffer.diagnostics;
    if (!s.page && s.problems) {
        if (d.any()) {
            std::vector<Node> parts;
            if (d.errors) parts.push_back(counted(Icon::circle_x, face::fg_error, d.errors));
            if (d.warnings) parts.push_back(counted(Icon::triangle_alert, face::fg_warning, d.warnings));
            if (d.notes) parts.push_back(counted(Icon::info, face::fg_info, d.notes));
            seg(ModeSeg::diagnostics, h_list(std::move(parts), 8).build(), "Problems in this file \u2014 click to list them");
        } else {
            seg(ModeSeg::diagnostics,
                IconText{.look = l, .icon = Icon::check, .text = "No problems", .icon_ink = face::fg_success}.view(c),
                "No errors or warnings in this file");
        }
    }
    if (!s.page && s.position) {
        std::string at = "Ln " + std::to_string(s.point.line + 1) + ", Col " + std::to_string(s.point.col + 1);
        // what is selected, as every editor says it: "(3 lines, 120 selected)"
        if (s.more_cursors > 0) at += " (" + std::to_string(s.more_cursors + 1) + " cursors)";
        else if (s.sel_lines > 1) at += " (" + std::to_string(s.sel_lines) + " lines, " + std::to_string(s.sel_chars) + " selected)";
        else if (s.sel_chars > 0) at += " (" + std::to_string(s.sel_chars) + " selected)";
        seg(ModeSeg::position,
            (text_owned(std::move(at)) |
             font(l.ui_small) | fg(face::fg_dim)).build(),
            "Line and column \u2014 click to go to a line");
    }
    if (s.buffer.vc_branch && s.branch)
        seg(ModeSeg::vc,
            IconText{.look = l, .icon = Icon::git_branch, .text = *s.buffer.vc_branch, .icon_ink = face::fg_success}.view(c),
            "Git branch \u2014 click for commit, push, pull");
    if (!s.page && s.language)
        seg(ModeSeg::major_mode,
            (text_owned(s.buffer.major_mode) | font(l.ui_small) | semibold | fg(face::fg_accent)).build(),
            "Language \u2014 click to choose another");
    if (s.buffer.modified && !s.page)
        seg(ModeSeg::state,
            (h(node(Dot{}.view(c)), text<"Unsaved"> | font(l.ui_small) | fg(face::fg_dim)) | gap(5) | align(mayag::Align::center)).build(),
            "Unsaved changes \u2014 click to save");
    return (h_list(std::move(segs), 2) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
