// eemacs::app — keys drawn ahead of Lisp (backend.hpp: type_to_lisp).
//
// What is drawn ahead is one character put in, or one taken out, on the
// cursor's line of the selected pane: the line's text, its colours (the
// token the cursor is in grows or shrinks with it), what is shown on it that
// isn't its text (an inlay hint moves along), its problems' underlines, and
// the cursor. Lisp gets the key all the same, and its frame is the truth:
// nothing here is kept once a snapshot has the key.
//
// Only where the snapshot on screen is Lisp as it is now, but for keys drawn
// ahead already: anything else sent since (a click, a command's key) may
// move the cursor or change the buffer, and a guess after it would be drawn
// in the wrong place.

#include "editor/backend.hpp"
#include "editor/commands.hpp"
#include "editor/reduce.hpp"

#include <eemacs/core/keylat.hpp>

#include <algorithm>
#include <climits>
#include <string>

namespace eemacs::app {

namespace {

using eemacs::core::SyntaxSpan;

[[nodiscard]] bool word_byte(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u == '_' || u >= 0x80;
}

/// `text` is one character that goes in as a letter does: one of Lisp's
/// plain characters, or a letter of another alphabet that takes a cell (not
/// an accent drawn on the letter before it, nothing two cells wide).
[[nodiscard]] bool plain_text(const eemacs::core::Snapshot& s, std::string_view text) noexcept {
    if (text.size() == 1) return static_cast<unsigned char>(text[0]) >= 0x20 && s.plain_chars.find(text[0]) != std::string::npos;
    if (text.size() != 2 || s.plain_chars.find('a') == std::string::npos) return false;
    const auto a = static_cast<unsigned char>(text[0]), b = static_cast<unsigned char>(text[1]);
    if ((a & 0xE0) != 0xC0 || (b & 0xC0) != 0x80) return false;
    const unsigned cp = (static_cast<unsigned>(a & 0x1F) << 6) | (b & 0x3F);
    return cp >= 0xC0 && cp < 0x530 && !(cp >= 0x300 && cp < 0x370) && cp != 0xD7 && cp != 0xF7;
}

/// The pane a key typed now lands in, when the frame knows what it does there.
[[nodiscard]] Window* pane(Model& m) {
    if (!g_engine || !m.snapshot) return nullptr;
    const auto& s = *m.snapshot;
    if (s.plain_chars.empty() || s.minibuffer || s.find || s.lisp_menu) return nullptr;
    Window* w = selected_window(m);
    if (!w || std::to_underlying(w->id) != s.selected || !w->vp.text) return nullptr;
    if (is_page(w->buffer.name) || w->buffer.readonly || w->vp.mark || w->markdown || w->table || w->pages || w->lisp_lines || w->utility || w->app_buffer ||
        w->terminal || w->web_view)
        return nullptr;
    const int l = w->vp.point.line;
    if (l < 0 || l >= w->vp.text->line_count() || w->vp.text->line(l).size() > 4096) return nullptr;
    if (const auto* d = w->vp.display.get(); d && (d->hidden(l) || d->rtl(l))) return nullptr;
    return w;
}

/// A line's runs after `n` bytes went in at byte `at`: the token the cursor
/// is in (or at the end of, or in front of, when what is typed is a letter
/// as its neighbour is) takes them; the runs after move along. A comment
/// that runs to the end of the line, or a string not closed yet, takes
/// whatever is typed at its end.
[[nodiscard]] std::vector<SyntaxSpan> runs_typed(std::span<const SyntaxSpan> was, std::string_view line, std::size_t at, std::size_t n,
                                                 bool word) {
    std::vector<SyntaxSpan> out(was.begin(), was.end());
    const auto a = static_cast<std::uint32_t>(at), k = static_cast<std::uint32_t>(n);
    const bool after_word = at > 0 && word_byte(line[at - 1]), before_word = at < line.size() && word_byte(line[at]);
    const auto open_ended = [&](const SyntaxSpan& s) {
        if (at != line.size() || s.end > line.size()) return false;
        const std::string_view run = line.substr(s.beg, s.end - s.beg);
        if (s.syntax == eemacs::core::Syntax::comment) return !run.ends_with("*/") && !run.ends_with("-->");
        if (s.syntax == eemacs::core::Syntax::string) return run.size() < 2 || run.back() != run.front();
        return false;
    };
    bool taken = false;
    for (auto& s : out) {
        if (s.end < a) continue;
        if (s.beg < a && a < s.end) { s.end += k; taken = true; }
        else if (s.end == a) {
            if (s.beg < a && ((word && after_word) || open_ended(s))) { s.end += k; taken = true; }
        } else if (s.beg == a && !taken && word && before_word) { s.end += k; taken = true; }
        else s.beg += k, s.end += k;
    }
    return out;
}
/// ... and after the `n` bytes before byte `at` were taken out.
[[nodiscard]] std::vector<SyntaxSpan> runs_erased(std::span<const SyntaxSpan> was, std::size_t at, std::size_t n) {
    std::vector<SyntaxSpan> out;
    out.reserve(was.size());
    const auto a = static_cast<std::uint32_t>(at), k = static_cast<std::uint32_t>(n), from = a - k;
    const auto moved = [&](std::uint32_t x) { return x <= from ? x : std::max(from, x - k); };
    for (auto s : was) {
        s.beg = moved(s.beg), s.end = moved(s.end);
        if (s.beg < s.end) out.push_back(s);
    }
    return out;
}

/// Column `c` of the cursor's line after `n` characters went in at column
/// `col` (n < 0: -n taken out before it). `end`: the end of a range (what
/// ends at the cursor does not grow).
[[nodiscard]] int col_moved(int c, int col, int n, bool end) noexcept {
    if (n > 0) return (end ? c > col : c >= col) ? c + n : c;
    const int from = col + n;
    return c <= from ? c : std::max(from, c + n);
}

// ── the colours Lisp gives ──────────────────────────────────────────────
//
// A letter drawn ahead takes the colour of the token it is typed into. But
// what a word is changes as it grows (`fo` a name, `for` a keyword), a new
// word has no token yet, and an operator has a colour of its own: drawn in
// the neighbour's colour, or none, they changed colour a frame later. So
// what Lisp made of each key drawn ahead is remembered -- this word after
// this kind of thing, the first letter of any word there, this operator --
// and used the next time the same is typed. Lisp's parser and the language
// server stay the only ones that know the language; this only repeats them.

constexpr std::uint32_t kPlain = 0;   // no run: the text's own colour
[[nodiscard]] constexpr std::uint32_t packed(const SyntaxSpan& s) noexcept {
    return (static_cast<std::uint32_t>(s.syntax) + 1) << 16 | s.face;
}
[[nodiscard]] const SyntaxSpan* covering(std::span<const SyntaxSpan> runs, std::size_t byte) noexcept {
    for (const auto& s : runs)
        if (s.beg <= byte && byte < s.end) return &s;
    return nullptr;
}
/// Text inside which a word is a word, not a name of the language's.
[[nodiscard]] bool prose(const SyntaxSpan* s) noexcept {
    using S = eemacs::core::Syntax;
    return s && (s->syntax == S::comment || s->syntax == S::string || s->syntax == S::heading);
}
struct WordAt { std::size_t beg = 0, end = 0; char before = '^'; };   // before: the last thing in front of it that isn't a space
[[nodiscard]] WordAt word_around(std::string_view line, std::size_t byte) noexcept {
    WordAt w{byte, byte + 1};
    while (w.beg > 0 && word_byte(line[w.beg - 1])) --w.beg;
    while (w.end < line.size() && word_byte(line[w.end])) ++w.end;
    for (std::size_t i = w.beg; i > 0; --i)
        if (line[i - 1] != ' ' && line[i - 1] != '\t') { w.before = line[i - 1]; break; }
    return w;
}
[[nodiscard]] std::string seen_key(std::string_view mode, char kind, char at, std::string_view word = {}) {
    std::string k;
    k.reserve(mode.size() + 3 + word.size());
    k.append(mode).push_back('\x1f');
    k.push_back(kind);
    k.push_back(at);
    k.append(word);
    return k;
}
/// Take bytes [beg, end) out of every run (one that reaches past both sides becomes two).
void cut(std::vector<SyntaxSpan>& runs, std::uint32_t beg, std::uint32_t end) {
    std::vector<SyntaxSpan> out;
    out.reserve(runs.size() + 1);
    for (const auto& s : runs) {
        if (s.end <= beg || s.beg >= end) { out.push_back(s); continue; }
        if (s.beg < beg) out.push_back({s.beg, beg, s.syntax, s.face});
        if (s.end > end) out.push_back({end, s.end, s.syntax, s.face});
    }
    runs = std::move(out);
}
void put(std::vector<SyntaxSpan>& runs, std::uint32_t beg, std::uint32_t end, std::uint32_t colour) {
    cut(runs, beg, end);
    if (colour == kPlain) return;
    const SyntaxSpan s{beg, end, static_cast<eemacs::core::Syntax>((colour >> 16) - 1), static_cast<std::uint16_t>(colour & 0xFFFF)};
    runs.insert(std::ranges::lower_bound(runs, beg, {}, &SyntaxSpan::beg), s);
}

/// `runs` are `line`'s after `c` went in at byte `at`: give it the colour Lisp gave the same before.
void recolour(const Model& m, std::string_view mode, std::vector<SyntaxSpan>& runs, std::string_view line, std::size_t at, char c) {
    using S = eemacs::core::Syntax;
    if (at >= line.size()) return;
    const SyntaxSpan* in = covering(runs, at);
    if (prose(in)) return;
    const auto found = [&](const std::string& key) -> const std::uint32_t* {
        const auto it = m.ahead_seen.find(key);
        return it == m.ahead_seen.end() ? nullptr : &it->second;
    };
    const auto a = static_cast<std::uint32_t>(at);
    if (!word_byte(c)) {
        if (c == ' ') { if (in && in->beg < a) cut(runs, a, a + 1); return; }   // (a space parts what it is typed into)
        if (const auto* colour = found(seen_key(mode, 'p', c))) put(runs, a, a + 1, *colour);
        return;
    }
    const WordAt w = word_around(line, at);
    const auto beg = static_cast<std::uint32_t>(w.beg), end = static_cast<std::uint32_t>(w.end);
    const auto* colour = found(seen_key(mode, 'W', w.before, line.substr(w.beg, w.end - w.beg)));
    if (!colour && w.end - w.beg == 1) colour = found(seen_key(mode, 'w', w.before));
    // (what a name is colours it as long as it is a name: the language server said so, and that it was
    // plain the last time, before the server knew, takes nothing away. Only a word of the language does.)
    const auto of = [](std::uint32_t packed_colour) { return packed_colour == kPlain ? S::text : static_cast<S>((packed_colour >> 16) - 1); };
    const auto name = [](S x) { return x == S::property || x == S::function || x == S::type; };
    if (colour && in && name(in->syntax) && (name(of(*colour)) || of(*colour) == S::text)) return;
    if (colour) put(runs, beg, end, *colour);
    else if (in && (in->syntax == S::op || in->syntax == S::punct)) cut(runs, beg, end);   // a name typed between two brackets is neither
}

/// Lisp's frame of exactly the key `a`, drawn ahead: remember what colour it gave it.
void learn(Model& m, const Model::Ahead& a) {
    if (a.text.size() != 1 || a.text[0] == ' ') return;
    const Window* w = selected_window(m);
    if (!w || !w->vp.text || !w->vp.text->doc.external_syntax()) return;
    const Text& t = *w->vp.text;
    const std::string_view line = t.line(w->vp.point.line);
    const std::size_t after = byte_of_col(line, w->vp.point.col);
    if (after == 0 || after > line.size() || line[after - 1] != a.text[0]) return;
    if (m.ahead_faces != m.snapshot->faces || m.ahead_seen.size() > 4096) {   // (other faces: the numbers of the old ones mean nothing)
        m.ahead_seen.clear();
        m.ahead_faces = m.snapshot->faces;
    }
    const auto runs = t.syntax(w->vp.point.line);
    const std::size_t at = after - 1;
    const SyntaxSpan* in = covering(runs, at);
    if (prose(in)) return;
    const auto colour = [&](std::size_t byte) {
        const SyntaxSpan* s = covering(runs, byte);
        return s ? packed(*s) : kPlain;
    };
    const std::string_view mode = w->buffer.major_mode;
    // (a run over more than the token is no colour of the token's: a line the parser gave up on, painted whole)
    if (!word_byte(a.text[0])) {
        if (in && std::ranges::any_of(line.substr(in->beg, std::min<std::size_t>(in->end, line.size()) - in->beg),
                                      [](char c) { return c == ' ' || word_byte(c); }))
            return;
        m.ahead_seen[seen_key(mode, 'p', a.text[0])] = colour(at);
        return;
    }
    const WordAt wd = word_around(line, at);
    if (in ? in->beg != wd.beg || in->end != wd.end : covering(runs, wd.beg) || covering(runs, wd.end - 1)) return;
    m.ahead_seen[seen_key(mode, 'W', wd.before, line.substr(wd.beg, wd.end - wd.beg))] = colour(wd.beg);
    if (wd.end - wd.beg == 1) m.ahead_seen[seen_key(mode, 'w', wd.before)] = colour(wd.beg);
}

// ── colours that hold still ─────────────────────────────────────────────
//
// A line that is being typed is wrong until it is done, and a parser reads
// it another way with each key: `std` in `std::vector<std` was a name, a
// type, a name, a type. What is behind the cursor has one change for free
// (`print` becomes a function as its bracket is typed); after that it keeps
// the colour it is drawn in until Lisp has said another for kColoursHold.
// Nothing goes back so soon to the colour it just had.

[[nodiscard]] std::uint32_t colour_at(std::span<const SyntaxSpan> runs, std::size_t byte) noexcept {
    const SyntaxSpan* s = covering(runs, byte);
    return s ? packed(*s) : kPlain;
}
/// The words and signs of `line` before byte `limit`: f(beg, end).
template <class F> void each_token(std::string_view line, std::size_t limit, F&& f) {
    for (std::size_t i = 0; i < limit;) {
        std::size_t e = i + 1;
        if (word_byte(line[i])) while (e < line.size() && word_byte(line[e])) ++e;
        if (e <= limit && line[i] != ' ' && line[i] != '\t') f(i, e);
        i = e;
    }
}
[[nodiscard]] std::size_t same_start(std::string_view a, std::string_view b) noexcept {
    return static_cast<std::size_t>(std::ranges::mismatch(a, b).in1 - a.begin());
}
[[nodiscard]] Model::Calm::Token& token(Model::Calm& c, std::size_t beg) {
    const auto b = static_cast<std::uint32_t>(beg);
    if (const auto it = std::ranges::find(c.tokens, b, &Model::Calm::Token::beg); it != c.tokens.end()) return *it;
    return c.tokens.emplace_back(Model::Calm::Token{.beg = b});
}
void turn(Model::Calm::Token& t, std::uint32_t was, Model::Calm::Clock::time_point now) { t.before = was, t.at = now, t.since = {}; }
void show_runs(Window& w, int line, std::vector<SyntaxSpan> runs) {
    auto now = std::make_shared<Text>();
    std::vector<std::vector<SyntaxSpan>> one;
    one.push_back(std::move(runs));
    now->doc = w.vp.text->doc.with_syntax(line, std::move(one));
    now->faces = w.vp.text->faces;
    w.vp.text = std::move(now);
}
/// A key was drawn ahead: that is the line as it is drawn now.
void drawn(Model& m, const Window& w, std::size_t from) {
    auto& c = m.calm;
    if (c.line != w.vp.point.line || c.buffer != w.buffer.name) return;
    c.text = w.vp.text->line(c.line);
    const auto runs = w.vp.text->syntax(c.line);
    std::erase_if(c.tokens, [&](const auto& t) { return t.beg >= from; });
    if (from > 0 && from < c.text.size() && word_byte(c.text[from]) && word_byte(c.text[from - 1])) {   // the word it went into
        const std::size_t beg = word_around(c.text, from).beg;
        if (const auto was = colour_at(c.runs, beg); was != colour_at(runs, beg)) turn(token(c, beg), was, Model::Calm::Clock::now());
    }
    c.runs.assign(runs.begin(), runs.end());
}
/// Lisp's frame, before the keys it hasn't: hold what changed behind the cursor.
void steady(Model& m) {
    auto& c = m.calm;
    c.held = false;
    Window* w = selected_window(m);
    const int l = w ? w->vp.point.line : -1;
    if (!w || !w->vp.text || l < 0 || l >= w->vp.text->line_count() || w->vp.text->line(l).size() > 4096) {
        c.line = -1;
        return;
    }
    const auto now = Model::Calm::Clock::now();
    const std::string line(w->vp.text->line(l));
    const auto lisps = w->vp.text->syntax(l);
    std::vector<SyntaxSpan> runs(lisps.begin(), lisps.end());
    c.lisps = runs;
    if (c.line != l || c.buffer != w->buffer.name || now - c.typed > std::chrono::seconds(1)) {   // nobody types here: Lisp's as it is
        c.line = l, c.buffer = w->buffer.name, c.tokens.clear();
        each_token(line, line.size() + 1, [&](std::size_t b, std::size_t) { c.tokens.push_back({.beg = static_cast<std::uint32_t>(b), .turned = true}); });
    } else {
        const std::size_t same = same_start(line, c.text), limit = std::min(same, byte_of_col(line, w->vp.point.col));
        std::erase_if(c.tokens, [&](const auto& t) { return t.beg >= same; });
        bool changed = false;
        each_token(line, limit, [&](std::size_t b, std::size_t e) {
            const auto was = colour_at(c.runs, b), is = colour_at(lisps, b);
            auto& t = token(c, b);
            if (was == is) { t.since = {}; return; }
            const bool back = is == t.before && now - t.at < kColoursHold, typing = e == limit;
            // (what a quote or a comment's sign makes of the text behind it is seen at once; it isn't taken back at once)
            const bool words = prose(covering(c.runs, b)) || prose(covering(lisps, b));
            if (words && !back) return turn(t, was, now);
            if (!back && (typing || !std::exchange(t.turned, true))) return turn(t, was, now);
            if (t.since == Model::Calm::Clock::time_point{}) t.since = now;
            if (now - t.since >= kColoursHold) return turn(t, was, now);
            put(runs, static_cast<std::uint32_t>(b), static_cast<std::uint32_t>(e), was);
            changed = true;
        });
        if (changed) show_runs(*w, l, runs), c.held = true;
    }
    c.text = line, c.runs = std::move(runs);
}

/// Put `text` in at the cursor of `w` ("": take out the character before
/// it). False, and nothing changed, when this is no key to draw ahead.
[[nodiscard]] bool draw(Model& m, Window& w, std::string_view text) {
    const auto& s = *m.snapshot;
    const Text& t = *w.vp.text;
    const Pos p = w.vp.point;
    const std::string_view line = t.line(p.line);
    if (p.col < 0 || p.col > col_count(line)) return false;
    const std::size_t at = byte_of_col(line, p.col);
    const bool erase = text.empty();
    if (erase) {
        // one of the plain characters, and no space (Backspace in a line's indentation takes a level of it)
        if (!s.plain_erase || at == 0 || line[at - 1] == ' ' || s.plain_chars.find(line[at - 1]) == std::string::npos) return false;
    } else if (!plain_text(s, text)) return false;
    const eemacs::core::TextPos tp{p.line, p.col};
    const auto e = erase ? eemacs::core::delete_backward(t, tp) : eemacs::core::replace_range(t, tp, tp, text);
    if (!e.changed || e.added != 0 || e.removed != 0) return false;
    const int n = erase ? -1 : col_count(text);

    // the text, with its colours where Lisp gives them. A lexed file's line is lexed again, and what
    // the language server said of it (the runs with a face) is laid over that as it was: without it
    // every key took the server's colours off the line until Lisp's frame brought them back
    const bool lisp_colours = t.doc.external_syntax();
    auto runs = erase ? runs_erased(t.doc.syntax(p.line), at, 1) : runs_typed(t.doc.syntax(p.line), line, at, text.size(), word_byte(text[0]));
    if (lisp_colours) {
        if (!erase && text.size() == 1 && m.ahead_faces == t.faces) recolour(m, w.buffer.major_mode, runs, e.new_line(0), at, text[0]);
    } else {
        std::erase_if(runs, [](const SyntaxSpan& s) { return s.face == 0; });
        for (auto& run : runs) run.syntax = eemacs::core::Syntax::text;
    }
    auto doc = t.doc.apply(e, nullptr, p.line + 1);
    if (lisp_colours || !runs.empty()) {
        std::vector<std::vector<SyntaxSpan>> one;
        one.push_back(std::move(runs));
        doc = lisp_colours ? doc.with_syntax(p.line, std::move(one)) : doc.with_syntax_over(p.line, std::move(one));
    }
    auto now = std::make_shared<Text>();
    now->doc = std::move(doc);
    now->faces = t.faces;
    if (w.vp.display) w.vp.display = w.vp.display->typed(now->doc, p.line, p.col, n);
    w.vp.text = std::move(now);

    // what is pinned to the line after the cursor goes with its text
    for (auto& d : w.vp.diagnostics) {
        if (d.range.beg.line == p.line) d.range.beg.col = col_moved(d.range.beg.col, p.col, n, false);
        if (d.range.end.line == p.line) d.range.end.col = std::max(col_moved(d.range.end.col, p.col, n, true),
                                                                  d.range.beg.line == p.line ? d.range.beg.col : 0);
    }
    static thread_local std::vector<eemacs::core::OverlayOnLine> here;
    w.vp.decorations.on(p.line, here);
    if (std::ranges::any_of(here, [&](const auto& o) { return o.end > p.col + std::min(n, 0); })) {
        auto all = w.vp.decorations.all();
        for (auto& o : all) {
            if (o.beg_line == p.line) o.beg_col = col_moved(o.beg_col, p.col, n, false);
            if (o.end_line == p.line && o.end_col != INT_MAX) o.end_col = col_moved(o.end_col, p.col, n, true);
        }
        std::erase_if(all, [](const auto& o) { return o.beg_line == o.end_line && o.end_col <= o.beg_col && o.kind != OverlayKind::cursor; });
        w.vp.decorations = Overlays(std::move(all));
    }
    w.vp.point.col += n;
    w.buffer.modified = true;
    TextArea::reveal_column(w.vp, m.look);
    drawn(m, w, erase ? at - 1 : at);
    return true;
}

/// Is the snapshot on screen Lisp as it is, but for the keys drawn ahead?
[[nodiscard]] bool lisp_known(const Model& m) {
    const auto sent = g_engine->sent();
    return m.snapshot->seq >= sent || (!m.ahead.empty() && m.ahead.back().seq == sent);
}

} // namespace

Cmd update(Model& m, const ColoursSettle&) {
    auto& c = m.calm;
    Window* w = selected_window(m);
    // (keys on their way: their frame settles it)
    if (!std::exchange(c.held, false) || !m.ahead.empty() || !w || !w->vp.text || w->vp.point.line != c.line || w->buffer.name != c.buffer ||
        w->vp.text->line(c.line) != c.text)
        return {};
    show_runs(*w, c.line, c.lisps);
    c.runs = c.lisps;
    for (auto& t : c.tokens) t.since = {};
    return {};
}

void type_to_lisp(Model& m, std::string_view text) {
    Window* w = pane(m);
    m.calm.typed = Model::Calm::Clock::now();
    const bool drawn = w && lisp_known(m) && draw(m, *w, text);
    g_engine->type(text);
    if (drawn) {
        m.ahead.push_back({g_engine->sent(), std::string(text)});
        eemacs::core::keylat::ahead(g_engine->sent());
    }
}

void key_to_lisp(Model& m, const mayag::KeyEvent& ev, const eemacs::core::Key& key) {
    bool drawn = false;
    if (ev.key == mayag::Key::backspace) m.calm.typed = Model::Calm::Clock::now();
    if (ev.key == mayag::Key::backspace && !ev.mods.ctrl && !ev.mods.alt && !ev.mods.shift && !ev.mods.super)
        if (Window* w = pane(m); w && lisp_known(m)) drawn = draw(m, *w, {});
    g_engine->send(key);
    if (drawn) {
        m.ahead.push_back({g_engine->sent(), std::string()});
        eemacs::core::keylat::ahead(g_engine->sent());
    }
}

void replay_ahead(Model& m) {
    for (const auto& a : m.ahead)
        if (a.seq == m.snapshot->seq) learn(m, a);
    steady(m);
    if (m.ahead.empty()) return;
    std::erase_if(m.ahead, [&](const Model::Ahead& a) { return a.seq <= m.snapshot->seq; });
    if (m.ahead.empty()) return;
    // a frame from before some of them (a timer's, a server's answer): they are still on their way
    auto left = std::move(m.ahead);
    m.ahead.clear();
    for (auto& a : left) {
        Window* w = pane(m);
        if (!w || !draw(m, *w, a.text)) { m.ahead.clear(); return; }   // not here any more: Lisp's frame says where
        m.ahead.push_back(std::move(a));
    }
}

} // namespace eemacs::app
