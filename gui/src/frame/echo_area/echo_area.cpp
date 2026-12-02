#include <eemacs/gui/frame/echo_area/echo_area.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

struct Look_ { std::optional<mayag::dsl::Icon> icon; mayag::var::Token tok; };

[[nodiscard]] Look_ look_of(echo::Severity s) noexcept {
    using I = mayag::dsl::Icon;
    switch (s) {
        case echo::Severity::info:    return {std::nullopt, face::fg_default};
        case echo::Severity::hint:    return {I::info, face::fg_dim};
        case echo::Severity::success: return {I::check, face::fg_success};
        case echo::Severity::warning: return {I::triangle_alert, face::fg_warning};
        case echo::Severity::error:   return {I::circle_x, face::fg_error};
    }
    return {std::nullopt, face::fg_default};
}

} // namespace

Node EchoArea::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;

    // pending keys as caps: "C-x" → [C-x] …
    std::vector<Node> keycaps;
    if (!keys.empty()) {
        std::size_t at = 0;
        while (at < keys.size()) {
            std::size_t sp = keys.find(' ', at);
            if (sp == std::string::npos) sp = keys.size();
            keycaps.push_back((h(text_owned(keys.substr(at, sp - at)) | font(l.ui_small) | monospace |
                                 fg(face::fg_default)) | sheet::kbd).build());
            at = sp + 1;
        }
        keycaps.push_back((text<"\u2026"> | font(l.ui) | fg(face::fg_faint)).build());
    }

    // the frame's status bar: the selected pane's file, at the right
    std::vector<Node> status_segs;
    if (status) {
        const FrameStatus& s = *status;
        const auto seg = [&](ModeSeg which, Node content, std::string_view tip) {
            status_segs.push_back((h(node(std::move(content))) | height(l.echo_h - 8) | pad(0, 8) |
                                   align(mayag::Align::center) | sheet::chip | tooltip(tip) |
                                   on(target::ModeLineSeg{s.window, which}))
                                      .build());
        };
        const auto& d = s.buffer.diagnostics;
        if (!s.page) {
            if (d.any()) {
                std::vector<Node> parts;
                if (d.errors) parts.push_back((h(node(icon(c, Icon::circle_x, 13, Rgb_(face::fg_error))),
                                                 text_owned(std::to_string(d.errors)) | font(l.ui_small) | fg(face::fg_dim))
                                               | gap(4) | align(mayag::Align::center)).build());
                if (d.warnings) parts.push_back((h(node(icon(c, Icon::triangle_alert, 13, Rgb_(face::fg_warning))),
                                                   text_owned(std::to_string(d.warnings)) | font(l.ui_small) | fg(face::fg_dim))
                                                 | gap(4) | align(mayag::Align::center)).build());
                if (d.notes) parts.push_back((h(node(icon(c, Icon::info, 13, Rgb_(face::fg_info))),
                                                text_owned(std::to_string(d.notes)) | font(l.ui_small) | fg(face::fg_dim))
                                              | gap(4) | align(mayag::Align::center)).build());
                seg(ModeSeg::diagnostics, h_list(std::move(parts), 8).build(), "Problems in this file \u2014 click to list them");
            } else {
                seg(ModeSeg::diagnostics,
                    (h(node(icon(c, Icon::check, 13, Rgb_(face::fg_success))),
                       text<"No problems"> | font(l.ui_small) | fg(face::fg_dim)) | gap(5) | align(mayag::Align::center)).build(),
                    "No errors or warnings in this file");
            }
            seg(ModeSeg::position,
                (text_owned("Ln " + std::to_string(s.point.line + 1) + ", Col " + std::to_string(s.point.col + 1)) |
                 font(l.ui_small) | fg(face::fg_dim)).build(),
                "Line and column \u2014 click to change line numbers");
        }
        if (s.buffer.vc_branch)
            seg(ModeSeg::vc,
                (h(node(icon(c, Icon::git_branch, 13, Rgb_(face::fg_success))),
                   text_owned(*s.buffer.vc_branch) | font(l.ui_small) | fg(face::fg_dim)) | gap(5) | align(mayag::Align::center)).build(),
                "Git branch \u2014 click for commit, push, pull");
        if (!s.page)
            seg(ModeSeg::major_mode,
                (text_owned(s.buffer.major_mode) | font(l.ui_small) | semibold | fg(face::fg_accent)).build(),
                "Language of this file");
        if (s.buffer.modified && !s.page)
            seg(ModeSeg::state,
                (h(box() | size(7, 7) | radius(3.5f) | bg(face::fg_warning),
                   text<"Unsaved"> | font(l.ui_small) | fg(face::fg_dim)) | gap(5) | align(mayag::Align::center)).build(),
                "Unsaved changes \u2014 click to save");
    }
    const auto line = [&](Node left) {
        return (h(node(std::move(left)), spacer(), h_list(std::move(keycaps), 4) | align(mayag::Align::center),
                  h_list(std::move(status_segs), 2) | align(mayag::Align::center))
                | gap(10) | height(l.echo_h) | pad(0, 8, 0, 14) | width(pct(100)) | align(mayag::Align::center))
            .build();
    };

    Node body = std::visit(overloaded{
        [&](const echo::Idle&) { return line(box().build()); },
        [&](const echo::Message& m) {
            const Look_ s = look_of(m.severity);
            std::vector<Node> parts;
            if (s.icon) parts.push_back(icon(c, *s.icon, 14, Rgb_(s.tok)));
            parts.push_back((text_owned(m.text) | font(l.ui) | fg(s.tok) | ellipsis | shrink()).build());
            return line((h_list(std::move(parts), 8) | align(mayag::Align::center) | min_size(0, 0) | shrink() |
                         starting(opacity(0.0f), translate(0, 3)) | transition()).build());
        },
        [&](const echo::Prompt& p) {
            std::vector<Node> rows;
            if (!p.lisp_lines.empty()) {   // the user's completion UI, as it composed the minibuffer
                const auto* styles = p.faces ? &p.faces->styles : nullptr;
                const auto rgb = [](std::uint32_t x) {
                    return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
                };
                for (std::size_t li = 0; li < p.lisp_lines.size(); ++li) {
                    const auto& ln = p.lisp_lines[li];
                    const std::string_view s = ln.text;
                    std::vector<Node> runs;
                    const auto plain = [&](std::size_t a, std::size_t b) {
                        if (b > a) runs.push_back((text_owned(std::string(s.substr(a, b - a))) | font(l.code) | monospace | no_ligatures |
                                                   fg(face::fg_default)).build());
                    };
                    std::size_t at = 0;
                    for (const auto& r : ln.runs) {
                        const std::size_t a = std::max<std::size_t>(r.beg, at), b = std::min<std::size_t>(r.end, s.size());
                        if (b <= a) continue;
                        plain(at, a);
                        auto run = text_owned(std::string(s.substr(a, b - a))) | font(l.code) | monospace | no_ligatures;
                        if (styles && r.face < styles->size()) {
                            const auto& fs = (*styles)[r.face];
                            run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(face::fg_default);
                            if (fs.bold) run = std::move(run) | bold;
                            if (fs.italic) run = std::move(run) | italic;
                            if (fs.underline) run = std::move(run) | underline;
                            if (fs.has_bg) runs.push_back((h(node(std::move(run).build())) | bg(rgb(fs.bg))).build());
                            else runs.push_back(std::move(run).build());
                        } else {
                            runs.push_back((std::move(run) | fg(face::fg_default)).build());
                        }
                        at = b;
                    }
                    plain(at, s.size());
                    Node row = (h_list(std::move(runs)) | height(l.line_h) | align(mayag::Align::center) | pad(0, 12)).build();
                    if (static_cast<int>(li) == p.cursor_line) {
                        const float x = 12 + static_cast<float>(p.cursor_col) * l.cell_w;
                        row = z(node(std::move(row)), box() | size(2, l.line_h - 4) | bg(face::cursor) | absolute(x, 2)).build();
                    }
                    rows.push_back(std::move(row));
                }
                return (v_list(std::move(rows)) | width(pct(100)) | pad(4, 0)).build();
            }
            rows.push_back(p.minibuffer.view(c));
            if (p.completions) rows.push_back(p.completions->view(c));
            return (v_list(std::move(rows)) | width(pct(100))).build();
        },
    }, state);

    return (v(box() | height(1) | width(pct(100)) | bg(face::line_border), node(std::move(body)))
            | width(pct(100)) | bg(face::bg_bar) | on(target::EchoArea{}) |
            role(mayag::a11y::Role::group) | label("echo area"))
        .build();
}

} // namespace eemacs::gui
