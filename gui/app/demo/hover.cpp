// demo — hover cards: rest the pointer on a word, after a moment a card
// explains it. A problem under the pointer wins (flymake's message, in a red
// or amber card); otherwise the word's documentation (eldoc). Moving to
// another word, typing, clicking or scrolling dismisses it.

#include "demo/reduce.hpp"

#include <array>

namespace demo {

namespace {

using namespace std::chrono_literals;
constexpr auto kHoverDelay = 450ms;   // long enough not to flicker while the pointer travels

struct Doc { std::string_view word, signature, body; };

/// What the demo "knows" about the symbols in its sample C++ buffer (a real
/// build asks the language server; the card is the same).
constexpr auto kDocs = std::to_array<Doc>({
    {"TextArea", "struct TextArea", "The body of a window: gutter, text and scroll bar."},
    {"view", "Node TextArea::view(const Ctx& c) const", "Build the window body. Only the visible rows are built, so the cost doesn't grow with the file."},
    {"pos_at", "static Pos TextArea::pos_at(const Text& t, const ScrollState& s, Vec2 local) noexcept", "The buffer position under a point in the text area."},
    {"syntax_at", "Syn syntax_at(const std::vector<SynSpan>& spans, std::size_t b) noexcept", "The syntax class of the span covering byte b."},
    {"SynSpan", "struct SynSpan { std::uint32_t beg, len; Syn syn; }", "A syntax class over a run of bytes on one line."},
    {"Syn", "enum class Syn : std::uint8_t", "Syntax classes (keyword, type, string, comment...), each drawn in its own face."},
    {"Node", "class mayag::Node", "One element of the widget tree: layout, style and children."},
    {"Ctx", "struct mayag::Ctx", "What a view can ask the frame for: fonts, size, theme, overlays."},
    {"Text", "struct Text", "A buffer's lines with their syntax spans, shared between windows."},
    {"ScrollState", "struct mayag::ScrollState", "A scroll position kept in the model: offset, viewport and content size."},
    {"Vec2", "struct mayag::Vec2 { float x, y; }", "A point or size in logical pixels."},
    {"line_runs", "Node line_runs(const Text& t, int li, const Look& l)", "One line of text as styled runs: syntax faces, selection, matches."},
    {"scroll_node", "Node scroll_node(std::vector<Node> rows, const ScrollState& s)", "Lay rows out in a scrolling viewport."},
    {"first", "const int first", "The first line drawn: the scroll offset divided by the line height."},
    {"last", "const int last", "One past the last line drawn (plus two for smooth scrolling)."},
    {"layers", "std::vector<Node> layers", "The visible lines, built top to bottom."},
    {"look", "Look TextArea::look", "The frame's measured metrics: line height, cell width, type sizes."},
    {"line_h", "float Look::line_h", "The height of one buffer line, in pixels."},
    {"cell_w", "float Look::cell_w", "The width of one monospace cell, measured from the real font."},
    {"upper_bound", "std::ranges::upper_bound(range, value, comp, proj)", "The first element greater than value, in a sorted range."},
    {"clamp", "std::clamp(const T& v, const T& lo, const T& hi)", "v, kept between lo and hi."},
    {"floor", "std::floor(float x)", "The largest whole number not greater than x."},
    {"ceil", "std::ceil(float x)", "The smallest whole number not less than x."},
    {"vector", "class std::vector<T>", "A growable array."},
    {"reserve", "void std::vector<T>::reserve(size_type n)", "Make room for n elements up front, so pushing them doesn't reallocate."},
    {"push_back", "void std::vector<T>::push_back(T value)", "Append an element."},
    {"col_count", "int col_count(std::string_view s) noexcept", "How many columns a line takes (code points, tabs expanded)."},
});

[[nodiscard]] const Doc* doc_for(std::string_view word) noexcept {
    for (const auto& d : kDocs)
        if (d.word == word) return &d;
    return nullptr;
}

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
            t.footer = easy ? "Problems also show in the status bar" : "flymake \u00B7 M-x flymake-show-buffer-diagnostics";
            return t;
        }
    if (const Doc* d = doc_for(word_text(m, h))) {
        Tooltip t{.title = std::string(d->signature), .body = {std::string(d->body)}, .max_width = 420};
        if (!easy) t.footer = "eldoc";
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
    return Cmd::after(jaal::key("hover"), std::chrono::duration_cast<std::chrono::milliseconds>(kHoverDelay),
                      Msg{HoverFire{seq}});
}

Cmd update(Model& m, const HoverFire& h) {
    if (h.seq != m.hover_seq || !m.hover_pending) return {};   // the pointer moved on
    m.hover = m.hover_pending;
    m.hover_pending.reset();
    return {};
}

} // namespace demo
