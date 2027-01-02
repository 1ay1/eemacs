#include <eemacs/gui/widgets/frame/window_tree/window/mode_line/mode_line.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>

#include <algorithm>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

using namespace mayag::dsl;
using mayag::pct;
using Rgb_ = mayag::Color<mayag::Srgb>;

[[nodiscard]] std::string_view eol_name(Eol e) noexcept {
    switch (e) {
        case Eol::lf:   return "LF";
        case Eol::crlf: return "CRLF";
        case Eol::cr:   return "CR";
    }
    return "LF";
}

/// A segment: its node, its measured width, and how long it survives.
struct Seg {
    Node  node;
    float w;
    int   priority;   // higher survives longer
    bool  right;
};

} // namespace

std::string plain_encoding(const BufferInfo& b) {
    std::string out = b.encoding == "UTF-8" ? std::string() : b.encoding;
    if (b.eol != Eol::lf) out += (out.empty() ? "" : " ") + std::string(eol_name(b.eol));
    return out;
}

Node ModeLine::view(const Ctx& c) const {
    const Look& l = look;
    const auto dim = active ? face::fg_dim : face::fg_faint;
    const auto ink = active ? face::fg_default : face::fg_faint;
    constexpr float kPad = 14, kGap = 2;   // per-segment padding, gap between

    std::vector<Seg> segs;
    const auto add = [&](ModeSeg s, Node content, float content_w, std::string_view tip, int prio, bool right) {
        segs.push_back({Chip{.look = l, .target = target::ModeLineSeg{window, s}, .tip = std::string(tip),
                             .height = l.mode_h - 6, .pad_x = kPad / 2}.view(c, std::move(content)),
                        content_w + kPad, prio, right});
    };
    const auto text_w = [&](std::string_view s, float size, bool mono = false) { return l.advance(c, s, size, mono); };

    // ── left ──────────────────────────────────────────────────────────────
    const bool P = l.plain;
    const auto tip = [P](std::string_view plain_, std::string_view emacs) { return P ? plain_ : emacs; };
    add(ModeSeg::badge,
        (h(text_owned(std::to_string(number)) | font(l.ui_small) | bold | fg(active ? face::fg_on_accent : face::fg_dim))
         | size(18, 18) | center | radius(corner(5)) | bg(active ? face::fg_accent : face::fade(face::fg_default, 0.10f))).build(),
        18, tip("Pane number \u2014 click to focus this pane", "Window number \u2014 mouse-1: select"), 100, false);
    if (recording)
        add(ModeSeg::badge,
            (h(node(Dot{.ink = face::fg_error}.view(c)),
               text_owned(*recording) | font(l.ui) | fg(face::fg_error)) | gap(5) | align(mayag::Align::center)).build(),
            12 + text_w(*recording, l.ui),
            tip("Recording your keystrokes \u2014 run Record Keystrokes again to stop",
                "Defining keyboard macro \u2014 C-x ) to finish"), 90, false);
    if (!page) {
        Node state = buffer.readonly ? icon(c, Icon::key, 13, Rgb_(face::fg_error))
                   : buffer.modified ? Dot{.size = 8}.view(c)
                                     : icon(c, Icon::check, 13, Rgb_(dim));
        add(ModeSeg::state, std::move(state), 13,
            buffer.readonly ? tip("Read-only \u2014 this file can't be changed", "Read-only buffer")
            : buffer.modified ? tip("Unsaved changes \u2014 click to save", "Modified \u2014 mouse-1: save")
                              : tip("All changes saved", "Saved"), 95, false);
    }
    add(ModeSeg::buffer,
        (h(node(file_icon(c.theme, buffer.name, 12).build()),
           text_owned(buffer.name) | font(l.ui) | semibold | fg(ink)) | gap(6) | align(mayag::Align::center)).build(),
        22 + text_w(buffer.name, l.ui), tip("Click to switch to another file", "Buffer \u2014 mouse-1: switch-to-buffer"), 99, false);
    if (!page) {
        const int pct_ = total_lines <= 1 ? 100 : point.line * 100 / std::max(1, total_lines - 1);
        const std::string lc = P ? "Ln " + std::to_string(point.line + 1) + ", Col " + std::to_string(point.col + 1)
                                 : std::to_string(point.line + 1) + ":" + std::to_string(point.col);
        const std::string pc = P ? std::string() : std::to_string(pct_) + "%";
        add(ModeSeg::position,
            (h(text_owned(lc) | font(l.ui) | fg(ink), text_owned(pc) | font(l.ui_small) | fg(dim))
             | gap(pc.empty() ? 0 : 8) | align(mayag::Align::center)).build(),
            text_w(lc, l.ui) + (pc.empty() ? 0 : 8 + text_w(pc, l.ui_small)),
            tip("Line and column \u2014 click to change line numbers", "Line:column, percent \u2014 mouse-1: cycle line numbers"),
            80, false);
    }

    // ── right ─────────────────────────────────────────────────────────────
    if (!page && (buffer.diagnostics.any() || (P && active))) {
        std::vector<Node> parts;
        float w = 0;
        const auto count = [&](int n, Icon ic, mayag::var::Token tok) {
            if (n == 0) return;
            const std::string s = std::to_string(n);
            parts.push_back(IconText{.look = l, .icon = ic, .text = s, .ink = active ? tok : face::fg_faint, .size = l.ui, .gap = 4}.view(c));
            w += (w > 0 ? 10 : 0) + 17 + text_w(s, l.ui);
        };
        count(buffer.diagnostics.errors, Icon::circle_x, face::fg_error);
        count(buffer.diagnostics.warnings, Icon::triangle_alert, face::fg_warning);
        count(buffer.diagnostics.notes, Icon::info, face::fg_info);
        if (parts.empty()) {   // plain: say it's fine, so the absence of errors reads as a result
            parts.push_back(IconText{.look = l, .icon = Icon::check, .text = "No problems", .ink = dim, .icon_ink = face::fg_success, .size = l.ui}.view(c));
            w = 18 + text_w("No problems", l.ui);
        }
        add(ModeSeg::diagnostics, (h_list(std::move(parts)) | gap(10)).build(), w,
            tip("Problems in this file \u2014 click to list them", "Flymake \u2014 mouse-1: list diagnostics"), 70, true);
    }
    if (buffer.vc_branch && !page)
        add(ModeSeg::vc,
            IconText{.look = l, .icon = Icon::git_branch, .text = *buffer.vc_branch, .ink = ink,
                     .icon_ink = active ? face::fg_success : face::fg_faint, .size = l.ui}.view(c),
            18 + text_w(*buffer.vc_branch, l.ui), tip("Git branch \u2014 click for commit, push, pull", "Git branch \u2014 mouse-1: magit-dispatch"), 60, true);
    if (!page)
    add(ModeSeg::major_mode,
        (text_owned(buffer.major_mode) | font(l.ui) | semibold | fg(active ? face::fg_accent : face::fg_faint)).build(),
        text_w(buffer.major_mode, l.ui), tip("Language of this file", "Major mode \u2014 mouse-1: describe-mode"), 85, true);
    if (!buffer.minor_modes.empty()) {
        std::string s;
        for (const auto& m : buffer.minor_modes) s += (s.empty() ? "" : " \u00B7 ") + m;
        add(ModeSeg::minor_modes, (text_owned(s) | font(l.ui_small) | fg(dim)).build(), text_w(s, l.ui_small),
            "Minor modes \u2014 mouse-1: toggle", 30, true);
    }
    if (!P && !page) {   // encoding / line endings: noise for a beginner
        const std::string enc = buffer.encoding + " " + std::string(eol_name(buffer.eol));
        add(ModeSeg::encoding, (text_owned(enc) | font(l.ui_small) | fg(dim)).build(), text_w(enc, l.ui_small),
            tip("File encoding and line endings", "Coding system \u2014 mouse-1: change"), 40, true);
    }

    // ── responsive: drop the lowest priority until the bar fits ──────────
    const float budget = avail - 16 - 24;   // bar padding + a minimum gap in the middle
    const auto total = [&] {
        float t = 0;
        for (const auto& s : segs) t += s.w + kGap;
        return t;
    };
    while (total() > budget && segs.size() > 2)
        segs.erase(std::ranges::min_element(segs, {}, &Seg::priority));

    std::vector<Node> left, right;
    for (auto& s : segs) (s.right ? right : left).push_back(std::move(s.node));
    return (v(node(Hairline{.fill = true}.view(c)),
              h(h_list(std::move(left), kGap) | align(mayag::Align::center),
                spacer(),
                h_list(std::move(right), kGap) | align(mayag::Align::center))
                  | grow() | width(pct(100)) | pad(0, 8) | align(mayag::Align::center))
            | height(l.mode_h) | width(pct(100)) | bg(active ? face::bg_bar_active : face::bg_bar) |
            cursor(mayag::CursorShape::resize_v) | on(target::ModeLine{window}) |
            role(mayag::a11y::Role::group) | label("mode line"))
        .build();
}

} // namespace eemacs::gui
