// demo — hover cards in the terminal: rest the pointer on a word in code and,
// after a moment, a card explains it: a problem on the word first (flymake),
// else its documentation (eldoc). What a card says and how long
// to wait come from eemacs::core, so the GUI and the terminal agree. Moving
// to another word, typing, clicking or scrolling dismisses it.

#include "demo/reduce.hpp"

#include <eemacs/core/hover.hpp>
#include <eemacs/core/problems.hpp>

namespace demo {

namespace {

[[nodiscard]] std::string_view word_text(const Model& m, const HoverTarget& h) {
    const Window* w = find_window(m.tree.root, h.window);
    if (!w) return {};
    const std::string_view line = w->vp.text->line(h.line);
    const std::size_t a = byte_of_col(line, h.beg), b = byte_of_col(line, h.end);
    return line.substr(a, b - a);
}

/// The word under the pointer, if it rests on a code window's text.
[[nodiscard]] std::optional<HoverTarget> word_under(const Model& m) {
    const auto& hv = m.pointer.hovered();
    if (!hv) return std::nullopt;
    const auto* ta = std::get_if<target::TextArea>(&hv->target);
    if (!ta) return std::nullopt;
    const Window* w = find_window(m.tree.root, ta->window);
    if (!w || is_page(w->buffer.name) || w->vp.text->lang != Lang::cpp) return std::nullopt;
    const Text& t = *w->vp.text;
    const int li = w->vp.top + hv->local.y;
    if (li < 0 || li >= t.line_count()) return std::nullopt;
    const Pos pos = TextArea::pos_at(t, w->vp.top, w->vp.hscroll, hv->local);
    const std::string_view line = t.line(li);
    if (pos.col >= col_count(line)) return std::nullopt;   // past the end of the line
    const auto span = eemacs::core::word_at_col(line, pos.col);
    if (!span) return std::nullopt;
    // hang the card from the word's first cell, so it doesn't jump as the
    // pointer slides along the word
    const Cell p = m.pointer.position();
    const int back = display_width_to(line, pos.col) - display_width_to(line, std::max(span->beg, w->vp.hscroll));
    return HoverTarget{ta->window, li, span->beg, span->end, {p.x - back, p.y}};
}

} // namespace

std::optional<Tooltip> hover_card(const Model& m, const HoverTarget& h) {
    const Window* w = find_window(m.tree.root, h.window);
    if (!w) return std::nullopt;
    const bool easy = beginner(m);
    // a problem on the word wins: flymake's message, titled in its severity's colour
    for (const Diagnostic& d : w->vp.diagnostics)
        if (d.range.beg.line == h.line && d.range.beg.col < h.end && h.beg < d.range.end.col) {
            const auto sev = d.severity == Severity::error     ? eemacs::core::ProblemSeverity::error
                           : d.severity == Severity::warning ? eemacs::core::ProblemSeverity::warning
                                                             : eemacs::core::ProblemSeverity::note;
            return Tooltip{.title = std::string(eemacs::core::problem_label(sev, easy)),
                           .body = {d.message},
                           .footer = std::string(eemacs::core::hover_footer(true, easy)),
                           .title_face = d.severity == Severity::error     ? Face::error
                                       : d.severity == Severity::warning ? Face::warning
                                                                         : Face::strong,
                           .max_width = 52};
        }
    const auto d = eemacs::core::symbol_doc(word_text(m, h), eemacs::core::Frontend::tui);
    if (!d) return std::nullopt;
    return Tooltip{.title = std::string(d->signature),
                   .body = {std::string(d->body)},
                   .footer = std::string(eemacs::core::hover_footer(false, beginner(m))),
                   .max_width = 52};
}

Cmd hover_moved(Model& m) {
    // cards only over plain code, never on top of a menu, prompt or popup
    if (m.minibuffer || m.open_menu || !std::holds_alternative<overlay::None>(m.overlay) ||
        !std::holds_alternative<grab::None>(m.grab)) {
        clear_hover(m);
        return {};
    }
    const auto under = word_under(m);
    if (under && (m.hover == under || m.hover_pending == under)) return {};   // still on the same word
    m.hover.reset();
    m.hover_pending.reset();
    if (!under || !hover_card(m, *under)) return {};
    m.hover_pending = under;
    const std::uint32_t seq = ++m.hover_seq;
    return Cmd::after(jaal::task_key("hover"), eemacs::core::kHoverDelay, Msg{HoverFire{seq}});
}

Cmd update(Model& m, HoverFire h) {
    if (h.seq != m.hover_seq || !m.hover_pending) return {};   // the pointer moved on
    m.hover = m.hover_pending;
    m.hover_pending.reset();
    return {};
}

} // namespace demo
