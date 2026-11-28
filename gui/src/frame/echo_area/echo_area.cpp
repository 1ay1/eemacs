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
    const auto line = [&](Node left) {
        return (h(node(std::move(left)), spacer(), h_list(std::move(keycaps), 4) | align(mayag::Align::center))
                | height(l.echo_h) | pad(0, 14) | width(pct(100)) | align(mayag::Align::center))
            .build();
    };

    Node body = std::visit(overloaded{
        [&](const echo::Idle&) { return line(box().build()); },
        [&](const echo::Message& m) {
            const Look_ s = look_of(m.severity);
            std::vector<Node> parts;
            if (s.icon) parts.push_back(icon(c, *s.icon, 14, Rgb_(s.tok)));
            parts.push_back((text_owned(m.text) | font(l.ui) | fg(s.tok) | ellipsis | shrink()).build());
            return line((h_list(std::move(parts), 8) | align(mayag::Align::center) | min_size(0, 0) |
                         starting(opacity(0.0f), translate(0, 3)) | transition()).build());
        },
        [&](const echo::Prompt& p) {
            std::vector<Node> rows;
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
