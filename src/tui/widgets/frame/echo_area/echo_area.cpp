#include <eemacs/tui/widgets/frame/echo_area/echo_area.hpp>

#include <maya/dsl.hpp>

#include <eemacs/core/commands.hpp>
#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/lisp_face.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

struct Look { std::string_view icon; Face face; };

[[nodiscard]] constexpr Look look(echo::Severity s) noexcept {
    switch (s) {
        case echo::Severity::info:    return {"", Face::echo_info};
        case echo::Severity::hint:    return {"", Face::echo_hint};
        case echo::Severity::warning: return {glyph::warning, Face::echo_warning};
        case echo::Severity::error:   return {glyph::error, Face::echo_error};
    }
    return {"", Face::echo_info};
}

template <class... F> struct overloaded : F... { using F::operator()...; };

} // namespace

int EchoArea::height() const noexcept {
    if (const auto* p = std::get_if<echo::Prompt>(&state))
        return 1 + (p->completions ? p->completions->height() : 0);
    if (const auto* l = std::get_if<echo::Lines>(&state))
        return std::max<int>(1, static_cast<int>(l->lines.size()));
    return 1;
}

Element EchoArea::view() const {
    using namespace maya::dsl;
    const auto one_row = maya::dsl::height(1);   // EchoArea::height() shadows the pipe
    Runs keys_r;
    if (!keys.empty()) keys_r.add(keys, Face::echo_hint).add(" ");

    // the frame's status bar: problems · Ln, Col · branch · language · unsaved
    std::vector<Element> status_chips;
    if (status) {
        const FrameStatus& s = *status;
        const auto add = [&](ModeSeg seg, Runs r) {
            const auto t = target::ModeLineSeg{s.window, seg};
            Runs padded(ix.hot(t) ? style(Face::mode_line_hot) : maya::Style{});
            const maya::Style b = ix.hot(t) ? style(Face::mode_line_hot) : maya::Style{};
            padded.pad(1, b).append(r).pad(1, b);
            status_chips.push_back(chip(std::move(padded), t));
        };
        const auto& d = s.buffer.diagnostics;
        Runs probs;   // its own chip: a click opens the Problems list
        if (d.errors) probs.add(glyph::error, Face::echo_error).add(" " + std::to_string(d.errors), Face::mode_line_dim);
        if (d.errors && d.warnings) probs.add("  ");
        if (d.warnings) probs.add(glyph::warning, Face::echo_warning).add(" " + std::to_string(d.warnings), Face::mode_line_dim);
        if (!d.any()) probs.add(glyph::check, Face::menu_check).add(" No problems", Face::mode_line_dim);
        if (d.any() || eemacs::core::mode_checked(s.buffer.major_mode)) add(ModeSeg::diagnostics, std::move(probs));
        Runs pos;
        pos.add("Ln " + std::to_string(s.point.line + 1) + ", Col " + std::to_string(s.point.col + 1), Face::mode_line_dim);
        add(ModeSeg::position, std::move(pos));
        if (s.buffer.vc_branch)
            add(ModeSeg::vc, Runs().add(glyph::branch, Face::mode_line_vc).add(" " + *s.buffer.vc_branch, Face::mode_line_dim));
        if (const std::string in = plain_encoding(s.buffer); !in.empty()) add(ModeSeg::encoding, Runs().add(in, Face::mode_line_dim));
        add(ModeSeg::major_mode, Runs().add(s.buffer.major_mode, Face::mode_line_mode));
        if (s.buffer.modified)
            add(ModeSeg::modified, Runs().add(glyph::modified, Face::mode_line_modified).add(" Unsaved", Face::mode_line_dim));
    }
    // the server the project is on, at the very left: a click says what can be done about it
    const auto left = [&]() -> Element {
        if (host.empty()) return Runs().element();
        const auto t = target::HostChip{};
        const maya::Style b = ix.hot(t) ? style(Face::mode_line_hot) : maya::Style{};
        Runs r(b);
        r.pad(1, b).add("\u21c4 ", host_up ? Face::menu_check : Face::echo_error).add(host, Face::mode_line_dim);
        if (!host_up) r.add(", not connected", Face::echo_error);
        return chip(std::move(r.pad(1, b)), t);
    };
    const auto right = [&] {
        std::vector<Element> kids;
        kids.push_back(std::move(keys_r).element());
        for (auto& e : status_chips) kids.push_back(std::move(e));
        return h(std::move(kids)).build();
    };

    return std::visit(overloaded{
        [&](const echo::Idle&) -> Element {
            return (h(left(), spacer(), right()) | one_row | region(target::EchoArea{})).build();
        },
        [&](const echo::Message& m) -> Element {
            const Look l = look(m.severity);
            Runs r;
            if (!l.icon.empty()) r.add(l.icon, l.face).add(" ");
            r.add(m.text, l.face);
            Element msg = maya::detail::box().shrink(1.f)(std::move(r).element());
            return (h(left(), std::move(msg), spacer(), right()) | one_row | overflow(maya::Overflow::Hidden) |
                    region(target::EchoArea{})).build();
        },
        [&](const echo::Lines& l) -> Element {
            std::vector<Element> rows;
            for (std::size_t i = 0; i < l.lines.size(); ++i)
                rows.push_back(FormatRow{
                    .line = l.lines[i], .faces = l.faces, .base = Face::default_,
                    .cursor = static_cast<int>(i) == l.cursor_line ? l.cursor_col : -1,
                });
            if (rows.empty()) rows.push_back(spacer());
            return (v(std::move(rows)) | region(target::EchoArea{})).build();
        },
        [&](const echo::Prompt& p) -> Element {
            Minibuffer mb = p.minibuffer;
            mb.ix = ix;
            if (!p.completions) return mb.view();
            Completions c = *p.completions;
            c.ix = ix;
            return v(mb, c).build();
        },
    }, state);
}

} // namespace eemacs::tui
