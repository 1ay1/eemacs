// eemacs::app — hover cards: rest the pointer on a word, after a moment a card
// explains it: what is wrong with it (flymake's problems, in a red or amber
// card), and under that the word's documentation (eldoc). Moving to
// another word, typing, clicking or scrolling dismisses it.

#include "editor/reduce.hpp"
#include "editor/backend.hpp"

#include <format>

#include <eemacs/core/changes.hpp>
#include <eemacs/core/hover.hpp>

namespace eemacs::app {

namespace {

[[nodiscard]] bool overlaps(const Range& a, const Range& b) noexcept {
    const auto before = [](Pos x, Pos y) { return x.line < y.line || (x.line == y.line && x.col < y.col); };
    return before(a.beg, b.end) && before(b.beg, a.end);
}

[[nodiscard]] bool word_char(char ch) noexcept {   // as word_at (text.cpp): my-add, café
    const auto u = static_cast<unsigned char>(ch);
    return std::isalnum(u) || ch == '_' || ch == '-' || u >= 0x80;
}

/// The word under window point `at`, if the pointer is over a code pane's text.
[[nodiscard]] std::optional<HoverTarget> word_under(const Model& m, mayag::Vec2 at) {
    std::optional<HoverTarget> out;
    for_each_window(m.tree, [&](const Window& w) {
        if (out || w.markdown || w.picture || w.table || w.pages || is_page(w.buffer.name)) return;
        const auto it = m.text_rects.find(std::to_underlying(w.id));
        if (it == m.text_rects.end() || !it->second.ready()) return;
        const mayag::Rect r{it->second.position.target(), it->second.extent.target()};
        // the gutter is the strip just left of the text column: a change mark there gets its own card
        const float gw = Gutter{.look = m.look, .total_lines = w.vp.text->line_count(), .numbers = w.lisp_numbers.value_or(w.app_buffer ? LineNumbers::off : w.display.numbers)}.px_width();
        if (at.x >= r.origin.x - gw && at.x < r.origin.x && at.y >= r.origin.y && at.y < r.origin.y + r.size.y) {
            // (on the bar itself: resting on a line's number or its fold arrow is not a question about the change)
            if (at.x >= r.origin.x - gw + 16) return;
            const int li = TextArea::pos_at(*w.vp.text, w.vp.pos, m.look, {0, at.y - r.origin.y}, TextArea::shown(w.vp, m.look)).line;
            if (w.vp.all_new && li < w.vp.text->line_count()) out = HoverTarget{w.id, Range{{li, 0}, {li, 0}}, {r.origin.x - gw, at.y}, true};
            for (const auto& f : w.vp.fringe)
                if (f.line == li && f.mark != FringeMark::breakpoint)
                    out = HoverTarget{w.id, Range{{li, 0}, {li, 0}}, {r.origin.x - gw, at.y}, true};
            return;
        }
        if (!r.contains(at)) return;
        const mayag::Vec2 local{at.x - r.origin.x, at.y - r.origin.y};
        const Text& t = *w.vp.text;
        const Pos p = TextArea::pos_at(t, w.vp.pos, m.look, local, TextArea::shown(w.vp, m.look), TextArea::text_x(w.vp, m.look));
        // past the end of the line is empty space, not the last word
        const mayag::Vec2 on = TextArea::place(w.vp, m.look, p);
        if (local.x < TextArea::text_x(w.vp, m.look) || local.x > on.x + m.look.cell_w || local.y > on.y + m.look.line_h) return;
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

/// What is wrong with the word, the worst first.
[[nodiscard]] std::vector<Tooltip::Problem> problems_at(const Window& w, const HoverTarget& h) {
    std::vector<Tooltip::Problem> out;
    for (const Diagnostic& d : w.vp.diagnostics) {
        if (!overlaps(d.range, h.word) || std::ranges::contains(out, d.message, &Tooltip::Problem::text)) continue;
        out.push_back({d.severity == Severity::error ? Tooltip::Kind::error : d.severity == Severity::warning ? Tooltip::Kind::warning : Tooltip::Kind::note, d.message});
    }
    std::ranges::stable_sort(out, {}, &Tooltip::Problem::kind);
    if (out.size() > 4) out.resize(4);
    return out;
}

/// What the word is: what Lisp said of it, or the bench's own.
[[nodiscard]] std::optional<Tooltip> docs_card(const Model& m, const HoverTarget& h, bool easy) {
    if (on_engine(m)) {   // the engine: eldoc's answer (the language server's hover, docstrings)
        const auto& doc = m.snapshot ? m.snapshot->hover_doc : std::nullopt;
        if (!doc || doc->window != std::to_underlying(h.window) || doc->line != h.word.beg.line + 1 ||
            doc->col != h.word.beg.col || doc->text.empty())
            return std::nullopt;
        if (doc->markdown) {   // as the language server wrote it: what fits a card, cut between lines
            std::string_view text = doc->text;
            std::size_t end = 0;
            bool fenced = false, cut = false;
            for (int n = 0; end < text.size(); ++n) {
                const std::size_t e = std::min(text.find('\n', end), text.size());
                const bool fence = text.substr(end, e - end).starts_with("```");
                if ((n >= 28 || e > 2400) && !fenced) { cut = true; break; }
                if (n >= 60) { cut = true; break; }
                if (fence) fenced = !fenced;
                end = std::min(e + 1, text.size());
            }
            std::string shown(text.substr(0, end));
            if (cut && fenced) shown += "\n```";
            if (cut) shown += "\n\n\u2026";
            Tooltip t{.markdown = std::move(shown), .max_width = 560};
            t.footer = std::string(eemacs::core::hover_footer(false, easy));
            return t;
        }
        // first line (a signature) as the title; the rest as paragraphs, markdown fences dropped
        std::vector<std::string> lines;
        for (std::size_t a = 0; a <= doc->text.size();) {
            const auto e = std::min(doc->text.find('\n', a), doc->text.size());
            std::string l = doc->text.substr(a, e - a);
            if (!l.starts_with("```") && !(lines.empty() && l.empty()) && lines.size() < 14) lines.push_back(std::move(l));
            a = e + 1;
        }
        if (lines.empty()) return std::nullopt;
        Tooltip t{.title = lines.front(), .max_width = 520};
        for (auto& l : std::span(lines).subspan(1)) {   // the card spaces its paragraphs itself
            l.erase(0, std::min(l.find_first_not_of(" \t"), l.size()));
            if (!l.empty()) t.body.push_back(std::move(l));
        }
        t.footer = std::string(eemacs::core::hover_footer(false, easy));
        return t;
    }
    if (const auto d = eemacs::core::symbol_doc(word_text(m, h), eemacs::core::Frontend::gui)) {
        Tooltip t{.title = std::string(d->signature), .body = {std::string(d->body)}, .max_width = 420};
        t.footer = std::string(eemacs::core::hover_footer(false, easy));
        return t;
    }
    return std::nullopt;
}

} // namespace

std::optional<Tooltip> hover_card(const Model& m, const HoverTarget& h) {
    const Window* w = find_window(m.tree, h.window);
    if (!w) return std::nullopt;
    const bool easy = beginner(m);
    if (h.gutter) {   // a change mark: what the line was (core's sample history; git in a real build)
        const int li = h.word.beg.line;
        std::optional<eemacs::core::ChangeKind> kind;
        if (w->vp.all_new) kind = eemacs::core::ChangeKind::added;
        for (const auto& f : w->vp.fringe)
            if (f.line == li)
                kind = f.mark == FringeMark::added      ? std::optional(eemacs::core::ChangeKind::added)
                     : f.mark == FringeMark::modified ? std::optional(eemacs::core::ChangeKind::modified)
                     : f.mark == FringeMark::removed  ? std::optional(eemacs::core::ChangeKind::removed)
                                                      : kind;
        if (!kind) return std::nullopt;
        std::vector<std::string_view> was;
        if (const Buffer* b = buffer_named(m, w->buffer.name))
            for (const auto& c : b->changes)
                if (c.line == li) was.assign(c.was.begin(), c.was.end());
        auto card = eemacs::core::change_card(*kind, was, easy);
        Tooltip t{.title = std::move(card.title), .code_title = false, .body = std::move(card.body), .max_width = 460};
        t.footer = std::move(card.footer);
        return t;
    }
    // a help-echo under the pointer (dired, help buttons, links): Lisp's text
    if (w->vp.hovered >= 0 && w->vp.hovered < static_cast<int>(w->vp.hover.size()))
        if (const auto& hr = w->vp.hover[static_cast<std::size_t>(w->vp.hovered)]; !hr.help.empty()) {
            Tooltip t{.title = hr.help, .code_title = false, .max_width = 420};
            return t;
        }
    std::vector<Tooltip::Problem> wrong = problems_at(*w, h);
    auto t = docs_card(m, h, easy);
    if (wrong.empty()) return t;
    if (!t) t = Tooltip{.max_width = 460};
    if (easy && on_engine(m)) t->footer = "Ctrl+. for fixes";   // (program.hpp: the key is about what the card is about)
    t->problems = std::move(wrong);
    return t;
}

namespace {
/// Lisp's mouse-face: the region under the pointer is highlighted, in every
/// window (child frames too). Pure model work; Lisp isn't asked.
void track_mouse_face(Model& m, mayag::Vec2 at) {
    const auto one = [&](Window& w) {
        int idx = -1;
        if (!w.vp.hover.empty()) {
            const auto it = m.text_rects.find(std::to_underlying(w.id));
            if (it != m.text_rects.end() && it->second.ready()) {
                const mayag::Rect r{it->second.position.target(), it->second.extent.target()};
                if (r.contains(at)) {
                    const mayag::Vec2 local{at.x - r.origin.x, at.y - r.origin.y};
                    const Pos p = TextArea::pos_at(*w.vp.text, w.vp.pos, m.look, local, TextArea::shown(w.vp, m.look), TextArea::text_x(w.vp, m.look));
                    const float col_f = (local.x - TextArea::text_x(w.vp, m.look)) / m.look.cell_w;
                    const bool on_text = col_f >= 0 && col_f < static_cast<float>(col_count(w.vp.text->line(p.line)));
                    for (std::size_t i = 0; on_text && i < w.vp.hover.size(); ++i) {
                        const auto& h = w.vp.hover[i];
                        const bool after_beg = p.line > h.beg.line || (p.line == h.beg.line && p.col >= h.beg.col);
                        const bool before_end = p.line < h.end.line || (p.line == h.end.line && p.col < h.end.col);
                        if (after_beg && before_end) { idx = static_cast<int>(i); break; }
                    }
                }
            }
        }
        w.vp.hovered = idx;
    };
    for_each_window(m.tree, one);
    for (auto& cf : m.child_frames) one(cf.window);
}
} // namespace

Cmd update(Model& m, const Moved& mv) {
    // a compositor repeats the position when the keyboard's focus changes: the
    // pointer hasn't moved (to the pixel), so a card a key dismissed stays away
    if (m.pointer && std::abs(mv.at.x - m.pointer->x) < 1.0f && std::abs(mv.at.y - m.pointer->y) < 1.0f) return {};
    m.pointer = mv.at;
    track_mouse_face(m, mv.at);
    // cards only over plain code, never on top of a menu, prompt or popup
    const auto delay = hover_delay(m);
    if (!delay || m.minibuffer || m.open_menu || !std::holds_alternative<overlay::None>(m.overlay) ||
        !std::holds_alternative<grab::None>(m.grab)) {
        clear_hover(m);
        return {};
    }
    const auto under = word_under(m, mv.at);
    const auto same = [&](const std::optional<HoverTarget>& h) {
        return h && under && h->window == under->window && h->word.beg.line == under->word.beg.line &&
               h->word.beg.col == under->word.beg.col && h->gutter == under->gutter;
    };
    if (same(m.hover) || same(m.hover_pending)) return {};   // still resting on the same word
    m.hover.reset();
    m.hover_pending = under;
    // with the engine any word may have documentation: Lisp is asked when the delay ends
    if (!under || (!on_engine(m) && !hover_card(m, *under))) { m.hover_pending.reset(); return {}; }
    if (on_engine(m) && !under->gutter && word_text(m, *under).empty()) { m.hover_pending.reset(); return {}; }
    const std::uint32_t seq = ++m.hover_seq;
    return Cmd::after(mayag::TaskKey{"hover"}, *delay,
                      Msg{HoverFire{seq}});
}

bool fix_hovered(Model& m) {
    if (!m.hover || m.hover->gutter || !g_engine) return false;
    const Window* w = find_window(m.tree, m.hover->window);
    if (!w || problems_at(*w, *m.hover).empty()) return false;
    g_engine->post(std::format("(eemacs-quick-fix-at {} {} {})", std::to_underlying(m.hover->window), m.hover->word.beg.line + 1, m.hover->word.beg.col));
    clear_hover(m);
    return true;
}

Cmd update(Model& m, const HoverFire& h) {
    if (h.seq != m.hover_seq || !m.hover_pending) return {};   // the pointer moved on
    m.hover = m.hover_pending;
    m.hover_pending.reset();
    // ask Lisp what the word is (the card shows once the answer is in a snapshot)
    if (on_engine(m) && g_engine && !m.hover->gutter)
        g_engine->post("(eemacs-hover " + std::to_string(std::to_underlying(m.hover->window)) + " " +
                       std::to_string(m.hover->word.beg.line + 1) + " " + std::to_string(m.hover->word.beg.col) +
                       ")");
    return {};
}

} // namespace eemacs::app
