#include <eemacs/gui/widgets/frame/echo_area/echo_area.hpp>

#include <algorithm>
#include <variant>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/echo_area/dock/dock.hpp>
#include <eemacs/gui/widgets/frame/echo_area/key_caps/key_caps.hpp>
#include <eemacs/gui/widgets/frame/echo_area/lisp_lines/lisp_lines.hpp>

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

    // the bottom bar's parts: the panel switches, the pending keys, the pane's status
    const auto none = [] { return (h_list(std::vector<Node>{}, 1) | align(mayag::Align::center)).build(); };
    std::optional<HostChip> server = host;
    if (server) server->look = l;
    Node docks = dock ? Dock{.look = l, .open = *dock}.view(c) : none();
    Node keycaps = KeyCaps{.look = l, .keys = keys}.view(c);
    // what the status may take: the bar less the switches, the edges and the gaps, and
    // less a third for a message while one shows (it shortens, but not to nothing)
    float room = 0;
    if (frame_w > 0) {
        room = frame_w - (dock ? 6.0f * 27.0f : 0.0f) - (server ? server->width(c) + 10.0f : 0.0f) - 22.0f - 40.0f;
        if (std::holds_alternative<echo::Message>(state)) room -= std::min(220.0f, frame_w * 0.3f);
        room = std::max(room, 1.0f);
    }
    Node status_segs = status ? Status{.look = l, .status = *status, .room = room}.view(c) : none();
    if (server) docks = (h(node(server->view(c)), node(std::move(docks))) | gap(8) | align(mayag::Align::center)).build();
    const auto line = [&](Node left) {
        return (h(node(std::move(docks)), node(std::move(left)), spacer(), node(std::move(keycaps)), node(std::move(status_segs)))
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
            if (!p.lisp_lines.empty())   // the user's completion UI, as it composed the minibuffer
                return (v(node(LispLinesView{.look = l, .lines = &p.lisp_lines, .faces = p.faces.get(), .cursor_line = p.cursor_line, .cursor_col = p.cursor_col}.view(c))) | width(pct(100)) | pad(4, 0)).build();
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
