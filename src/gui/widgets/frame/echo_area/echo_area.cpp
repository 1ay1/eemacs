#include <eemacs/gui/widgets/frame/echo_area/echo_area.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/echo_area/dock/dock.hpp>
#include <eemacs/gui/widgets/frame/echo_area/key_caps/key_caps.hpp>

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

Node lisp_lines_view(const Look& l, const std::vector<eemacs::core::FormatLine>& lines, const eemacs::core::FaceSet* faces,
                     int cursor_line, int cursor_col, float pad_x) {
    using namespace mayag::dsl;
    using mayag::pct;
    const auto* styles = faces ? &faces->styles : nullptr;
    const auto rgb = [](std::uint32_t x) {
        return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
    };
    std::vector<Node> rows;
    for (std::size_t li = 0; li < lines.size(); ++li) {
        const auto& ln = lines[li];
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
        Node row = (h_list(std::move(runs)) | height(l.line_h) | align(mayag::Align::center) | pad(0, pad_x)).build();
        if (static_cast<int>(li) == cursor_line) {
            const float x = pad_x + static_cast<float>(cursor_col) * l.cell_w;
            row = z(node(std::move(row)), box() | size(2, l.line_h - 4) | bg(face::cursor) | absolute(x, 2)).build();
        }
        rows.push_back(std::move(row));
    }
    return (v_list(std::move(rows)) | width(pct(100))).build();
}

Node EchoArea::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;

    // the bottom bar's parts: the panel switches, the pending keys, the pane's status
    const auto none = [] { return (h_list(std::vector<Node>{}, 1) | align(mayag::Align::center)).build(); };
    Node docks = dock ? Dock{.look = l, .open = *dock}.view(c) : none();
    Node keycaps = KeyCaps{.look = l, .keys = keys}.view(c);
    Node status_segs = status ? Status{.look = l, .status = *status}.view(c) : none();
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
                return (v(node(lisp_lines_view(l, p.lisp_lines, p.faces.get(), p.cursor_line, p.cursor_col))) | width(pct(100)) | pad(4, 0)).build();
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
