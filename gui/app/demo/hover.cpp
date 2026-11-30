// demo — hover cards: rest the pointer on a word, after a moment a card
// explains it. A problem under the pointer wins (flymake's message, in a red
// or amber card); otherwise the word's documentation (eldoc). Moving to
// another word, typing, clicking or scrolling dismisses it.

#include "demo/reduce.hpp"

#include <eemacs/core/hover.hpp>

namespace demo {

namespace {

[[nodiscard]] bool overlaps(const Range& a, const Range& b) noexcept {
    const auto before = [](Pos x, Pos y) { return x.line < y.line || (x.line == y.line && x.col < y.col); };
    return before(a.beg, b.end) && before(b.beg, a.end);
}

[[nodiscard]] bool word_char(char ch) noexcept {
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) || ch == '_';
}

/// The word under window point `at`, if the pointer is over a code pane's text.
[[nodiscard]] std::optional<HoverTarget> word_under(const Model& m, mayag::Vec2 at) {
    std::optional<HoverTarget> out;
    for_each_window(m.tree, [&](const Window& w) {
        if (out || is_page(w.buffer.name)) return;
        const auto it = m.text_rects.find(std::to_underlying(w.id));
        if (it == m.text_rects.end() || !it->second.ready()) return;
        const mayag::Rect r{it->second.position.target(), it->second.extent.target()};
        if (!r.contains(at)) return;
        const mayag::Vec2 local{at.x - r.origin.x, at.y - r.origin.y};
        const Text& t = *w.vp.text;
        const Pos p = TextArea::pos_at(t, *w.vp.scroll, m.look, local);
        // past the end of the line is empty space, not the last word
        const float col_f = (local.x - TextArea::kTextX) / m.look.cell_w;
        if (col_f < 0 || col_f >= static_cast<float>(col_count(t.line(p.line)))) return;
        const std::string_view line = t.line(p.line);
        const std::size_t b = byte_of_col(line, p.col);
        if (b >= line.size() || !word_char(line[b])) return;
        out = HoverTarget{w.id, word_at(t, p), at};
    });
    return out;
}

[[nodiscard]] std::string word_text(const Model& m, const HoverTarget& h) {
    const Window* w = find_window(m.tree, h.window);
    if (!w) return {};
    const std::string_view line = w->vp.text->line(h.word.beg.line);
    const std::size_t a = byte_of_col(line, h.word.beg.col), e = byte_of_col(line, h.word.end.col);
    return std::string(line.substr(a, e - a));
}

} // namespace

std::optional<Tooltip> hover_card(const Model& m, const HoverTarget& h) {
    const Window* w = find_window(m.tree, h.window);
    if (!w) return std::nullopt;
    const bool easy = beginner(m);
    for (const Diagnostic& d : w->vp.diagnostics)
        if (overlaps(d.range, h.word)) {
            Tooltip t{.title = d.message, .max_width = 420};
            t.kind = d.severity == Severity::error ? Tooltip::Kind::error
                   : d.severity == Severity::warning ? Tooltip::Kind::warning : Tooltip::Kind::note;
            t.footer = std::string(eemacs::core::hover_footer(true, easy));
            return t;
        }
    if (const auto d = eemacs::core::symbol_doc(word_text(m, h), eemacs::core::Frontend::gui)) {
        Tooltip t{.title = std::string(d->signature), .body = {std::string(d->body)}, .max_width = 420};
        t.footer = std::string(eemacs::core::hover_footer(false, easy));
        return t;
    }
    return std::nullopt;
}

Cmd update(Model& m, const Moved& mv) {
    // cards only over plain code, never on top of a menu, prompt or popup
    if (m.minibuffer || m.open_menu || !std::holds_alternative<overlay::None>(m.overlay) ||
        !std::holds_alternative<grab::None>(m.grab)) {
        clear_hover(m);
        return {};
    }
    const auto under = word_under(m, mv.at);
    const auto same = [&](const std::optional<HoverTarget>& h) {
        return h && under && h->window == under->window && h->word.beg.line == under->word.beg.line &&
               h->word.beg.col == under->word.beg.col;
    };
    if (same(m.hover) || same(m.hover_pending)) return {};   // still resting on the same word
    m.hover.reset();
    m.hover_pending = under;
    if (!under || !hover_card(m, *under)) { m.hover_pending.reset(); return {}; }
    const std::uint32_t seq = ++m.hover_seq;
    return Cmd::after(jaal::key("hover"), eemacs::core::kHoverDelay,
                      Msg{HoverFire{seq}});
}

Cmd update(Model& m, const HoverFire& h) {
    if (h.seq != m.hover_seq || !m.hover_pending) return {};   // the pointer moved on
    m.hover = m.hover_pending;
    m.hover_pending.reset();
    return {};
}

} // namespace demo
