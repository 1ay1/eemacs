// eemacs::core — the document (see document.hpp for the design).
//
// Representation: lines live in fixed-size chunks (64 lines), each chunk
// immutable and shared between versions. An edit rebuilds only the chunks
// whose lines changed (or, when the line count changes, re-chunks from the
// edit on by moving shared_ptrs to unchanged Line objects: their text and
// spans are never copied). Line N is a binary search over chunk starts.

#include <eemacs/core/document.hpp>
#include <eemacs/core/parallel.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <mutex>

#include "languages.hpp"

namespace eemacs::core {

namespace {

namespace ed = mayag::editor;

struct LexState {   // the carried lexer state (what flows from one line into the next): eight bytes
    ed::LineState lex{};   // (elisp: `string` says a string is still open)
    friend constexpr bool operator==(LexState, LexState) = default;
};
static_assert(sizeof(LexState) == 8);   // (two a line: what it starts in, what it leaves)

[[nodiscard]] constexpr Syntax syntax_of(ed::Tok t) noexcept {
    switch (t) {
    case ed::Tok::keyword:  return Syntax::keyword;
    case ed::Tok::type:     return Syntax::type;
    case ed::Tok::function: return Syntax::function;
    case ed::Tok::number:   return Syntax::number;
    case ed::Tok::string:   return Syntax::string;
    case ed::Tok::comment:  return Syntax::comment;
    case ed::Tok::op:       return Syntax::op;
    case ed::Tok::punct:    return Syntax::punct;
    case ed::Tok::constant: return Syntax::constant;
    case ed::Tok::macro:    return Syntax::preproc;
    case ed::Tok::property: return Syntax::property;
    case ed::Tok::special:  return Syntax::builtin;
    case ed::Tok::heading:  return Syntax::heading;
    case ed::Tok::text: case ed::Tok::count: return Syntax::text;
    }
    return Syntax::text;
}

/// Emacs Lisp: comments, strings (across lines), keywords, special forms,
/// defun names, quoted symbols.
LexState lex_lisp(std::string_view s, LexState in, std::vector<SyntaxSpan>& out) {
    static constexpr std::string_view kSpecial[] = {
        "defun", "defmacro", "defvar", "defcustom", "defconst", "defgroup", "defface", "lambda", "let", "let*",
        "if", "when", "unless", "cond", "progn", "setq", "setopt", "while", "dolist", "dotimes", "and", "or",
        "not", "require", "provide", "use-package", "with-eval-after-load", "add-hook", "interactive",
        "save-excursion", "condition-case", "unwind-protect", "pcase", "cl-defun", "define-key", "keymap-set"};
    const auto is_sym = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || std::string_view("-+*/_<>=!?:&%.").find(c) != std::string_view::npos ||
               static_cast<unsigned char>(c) >= 0x80;
    };
    const auto emit = [&](std::size_t a, std::size_t b, Syntax k) {
        if (b > a) out.push_back({static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b), k});
    };
    std::size_t i = 0;
    const std::size_t n = s.size();
    if (in.lex.string) {   // a string still open from above
        std::size_t j = 0;
        while (j < n && s[j] != '"') j += s[j] == '\\' ? 2 : 1;
        emit(0, std::min(j + 1, n), Syntax::string);
        if (j >= n) return in;
        i = j + 1;
        in.lex.string = 0;
    }
    bool after_def = false;
    while (i < n) {
        const char c = s[i];
        if (c == ';') { emit(i, n, Syntax::comment); break; }
        if (c == '"') {
            std::size_t j = i + 1;
            while (j < n && s[j] != '"') j += s[j] == '\\' ? 2 : 1;
            emit(i, std::min(j + 1, n), Syntax::string);
            if (j >= n) { in.lex.string = 1; return in; }
            i = j + 1;
            continue;
        }
        if (c == '\'' || c == '#') {   // 'symbol, #'function
            std::size_t j = i + 1;
            if (j < n && s[j] == '\'') ++j;
            const std::size_t k0 = j;
            while (j < n && is_sym(s[j])) ++j;
            if (j > k0) { emit(i, j, Syntax::constant); i = j; continue; }
            ++i;
            continue;
        }
        if (c == ':' && i + 1 < n && is_sym(s[i + 1])) {   // :keyword
            std::size_t j = i + 1;
            while (j < n && is_sym(s[j])) ++j;
            emit(i, j, Syntax::builtin);
            i = j;
            continue;
        }
        if (is_sym(c)) {
            std::size_t j = i;
            while (j < n && is_sym(s[j])) ++j;
            const std::string_view w = s.substr(i, j - i);
            if (after_def) { emit(i, j, Syntax::function); after_def = false; }
            else if (i > 0 && s[i - 1] == '(' && std::ranges::find(kSpecial, w) != std::end(kSpecial)) {
                emit(i, j, Syntax::keyword);
                after_def = w.starts_with("def") || w == "cl-defun" || w == "use-package";
            } else if (w == "t" || w == "nil") emit(i, j, Syntax::constant);
            else if (std::isdigit(static_cast<unsigned char>(w.front())) != 0) emit(i, j, Syntax::number);
            i = j;
            continue;
        }
        if (c == '(' || c == ')') emit(i, i + 1, Syntax::punct);
        ++i;
    }
    return in;
}

/// Lex one line from `in`; append its spans (plain text left out, adjacent
/// runs of the same kind merged) and return the state the next line starts in.
LexState lex(Lang lang, std::string_view s, LexState in, std::vector<SyntaxSpan>& out, std::vector<ed::Span>& scratch) {
    // A line this long is a file without line breaks (minified, generated,
    // data): its start is coloured, the rest is plain, and the next line starts
    // afresh. All of it was lexed again at every key (2 MB: 20 ms a key).
    constexpr std::size_t kLongest = 20'000;
    if (s.size() > kLongest) {
        std::size_t cut = kLongest;
        while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
        (void)lex(lang, s.substr(0, cut), in, out, scratch);
        return {};
    }
    if (lang == Lang::elisp) return lex_lisp(s, in, out);
    const ed::Language* L = language_of(lang);
    if (!L) return in;
    scratch.clear();
    in.lex = ed::highlight_line(*L, s, in.lex, scratch);
    for (const auto& sp : scratch) {
        const Syntax k = syntax_of(sp.kind);
        if (k == Syntax::text || sp.end <= sp.start) continue;
        if (!out.empty() && out.back().syntax == k && out.back().end == sp.start) out.back().end = sp.end;
        else out.push_back({sp.start, sp.end, k});
    }
    return in;
}

}  // namespace

std::vector<SyntaxSpan> colours_of(Lang l, std::string_view line) {
    std::vector<SyntaxSpan> out;
    std::vector<ed::Span> scratch;
    // (one that begins " * " is in a comment that was opened above)
    if (const std::size_t at = line.find_first_not_of(" \t"); at != std::string_view::npos && line.substr(at, 2) == "* " && (l == Lang::cpp || l == Lang::c || l == Lang::typescript || l == Lang::rust || l == Lang::go))
        return {{0, static_cast<std::uint32_t>(line.size()), Syntax::comment}};
    (void)lex(l, line, {}, out, scratch);
    return out;
}

// ── representation ───────────────────────────────────────────────────────

struct Document::Carry : LexState {
    Carry() = default;
    Carry(LexState s) : LexState(s) {}
};

struct Document::Line {
    std::string_view            text;
    std::shared_ptr<const void> own;   // what `text` lies in; nothing: the Block this line is one of
    std::vector<SyntaxSpan>     spans;
    LexState                    in{}, out{};   // lexer state flowing in and out of this line
    LineStamp                   stamp{};

    void say(std::string_view s) {
        auto o = std::make_shared<const std::string>(s);
        text = *o;
        own = std::move(o);
    }
};

/// The lines of a file just read, a chunk of them in one piece: two
/// allocations and not two for each line.
struct Document::Block {
    std::shared_ptr<const std::string> text;   // all of the file's
    std::vector<Line>                  lines;
};

struct Document::Chunk {
    mutable std::vector<std::shared_ptr<const Line>> lines;   // (by all(), where they are only read)

    // The lines of a file that nothing colours here are not made till one of them is looked at: of a log of
    // three million, a few hundred ever are.
    std::shared_ptr<const std::string> whole;   // (null: they are made)
    std::string_view                   text;    // these lines of it, without the last one's end
    int                                count = 0;
    std::uint32_t                      first_id = 0;
    mutable std::atomic<bool>          made = false;

    [[nodiscard]] int size() const noexcept { return whole ? count : static_cast<int>(lines.size()); }
    [[nodiscard]] const std::vector<std::shared_ptr<const Line>>& all() const {
        if (whole && !made.load(std::memory_order_acquire)) make();
        return lines;
    }
    /// f(text) for each line, none of them made for it.
    template <class F> void each_text(F&& f) const {
        if (!whole) { for (const auto& l : lines) f(l->text); return; }
        std::size_t at = 0;
        for (int i = 0; i < count; ++i) {
            const std::size_t nl = std::min(text.find('\n', at), text.size());
            f(text.substr(at, nl - at));
            at = nl + 1;
        }
    }
    void make() const {
        static std::mutex one;   // (a picture is drawn on another thread than the one that edits)
        const std::scoped_lock hold(one);
        if (made.load(std::memory_order_relaxed)) return;
        auto block = std::make_shared<Block>();
        block->text = whole;
        block->lines.reserve(static_cast<std::size_t>(count));
        lines.reserve(static_cast<std::size_t>(count));
        each_text([&](std::string_view s) {
            Line& line = block->lines.emplace_back();
            line.text = s;
            line.stamp = {first_id + static_cast<std::uint32_t>(lines.size()), 1};
            lines.emplace_back(block, &line);
        });
        made.store(true, std::memory_order_release);
    }
};

struct Document::Group {
    std::vector<ChunkPtr> chunks;
    std::vector<int>      starts;   // first line of each chunk, relative to the group
    int                   lines = 0;
};

namespace {
const std::string_view kEmpty{};

template <class T> using Shared = std::shared_ptr<const T>;

/// `was` again, to be given other colours.
template <class L> [[nodiscard]] std::shared_ptr<L> remade(const std::shared_ptr<const L>& was) {
    auto line = std::make_shared<L>(*was);
    if (!line->own) line->own = was;
    return line;
}

/// A group made from chunks (its chunk starts and line count computed).
template <class G, class C>
[[nodiscard]] std::shared_ptr<G> make_group(std::vector<C> chunks) {
    auto g = std::make_shared<G>();
    g->starts.reserve(chunks.size());
    for (const auto& c : chunks) { g->starts.push_back(g->lines); g->lines += c->size(); }
    g->chunks = std::move(chunks);
    return g;
}
}

Document::Document() {
    static std::atomic<std::uint64_t> next_doc{1};
    uid_ = next_doc.fetch_add(1, std::memory_order_relaxed);
    auto line = std::make_shared<Line>();
    line->stamp = {next_id_++, 1};
    auto chunk = std::make_shared<Chunk>();
    chunk->lines.push_back(std::move(line));
    set_groups({make_group<Group>(std::vector<ChunkPtr>{std::move(chunk)})});
}

void Document::set_groups(std::vector<GroupPtr> groups) {
    std::vector<int> starts;
    starts.reserve(groups.size());
    int at = 0;
    for (const auto& g : groups) { starts.push_back(at); at += g->lines; }
    count_ = at;
    groups_ = std::make_shared<const std::vector<GroupPtr>>(std::move(groups));
    group_starts_ = std::make_shared<const std::vector<int>>(std::move(starts));
}

Document::Where Document::find(int i) const noexcept {
    const auto& gs = *group_starts_;
    Where w;
    w.group = static_cast<std::size_t>(std::ranges::upper_bound(gs, i) - gs.begin()) - 1;
    w.group_start = gs[w.group];
    const Group& g = *(*groups_)[w.group];
    w.chunk = static_cast<std::size_t>(std::ranges::upper_bound(g.starts, i - w.group_start) - g.starts.begin()) - 1;
    w.chunk_start = w.group_start + g.starts[w.chunk];
    w.index = static_cast<std::size_t>(i - w.chunk_start);
    return w;
}

const std::shared_ptr<const Document::Line>& Document::held(int i) const noexcept {
    const Where w = find(i);
    return (*groups_)[w.group]->chunks[w.chunk]->all()[w.index];
}

const Document::Line& Document::at(int i) const noexcept { return *held(i); }

std::string_view Document::line(int i) const noexcept {
    if (i < 0 || i >= count_) return kEmpty;
    return at(i).text;
}

LineStamp Document::stamp(int i) const noexcept {
    if (i < 0 || i >= count_) return {};
    return at(i).stamp;
}

std::span<const SyntaxSpan> Document::syntax(int i) const noexcept {
    if (i < 0 || i >= count_) return {};
    return at(i).spans;
}

std::string Document::text() const {
    std::string out;
    each_line([&](std::string_view l) { out.append(l) += '\n'; });
    if (!out.empty()) out.pop_back();   // (the last has none)
    return out;
}

std::vector<std::string> Document::lines() const {
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(count_));
    each_line([&](std::string_view l) { out.emplace_back(l); });
    return out;
}

void Document::walk_lines(void (*f)(void*, std::string_view), void* g) const {
    for (const auto& group : *groups_)
        for (const auto& c : group->chunks) c->each_text([&](std::string_view l) { f(g, l); });
}

bool Document::same(const Document& o) const noexcept { return groups_ == o.groups_; }

namespace {
/// The colours of the line `was`, on the text `now` it became: what changed in
/// it is between what they begin and end with alike. Nothing, where that is less
/// than half of either (another line).
[[nodiscard]] std::optional<std::vector<SyntaxSpan>> carried(std::string_view was, std::string_view now, const std::vector<SyntaxSpan>& spans) {
    const std::size_t most = std::min(was.size(), now.size());
    auto head = static_cast<std::size_t>(std::mismatch(was.begin(), was.begin() + static_cast<std::ptrdiff_t>(most), now.begin()).first - was.begin());
    std::size_t tail = 0;
    while (tail < most - head && was[was.size() - 1 - tail] == now[now.size() - 1 - tail]) ++tail;
    const auto inside = [&](std::size_t at) { return at < now.size() && (static_cast<unsigned char>(now[at]) & 0xC0) == 0x80; };   // (of a character)
    while (head > 0 && inside(head)) --head;
    while (tail > 0 && inside(now.size() - tail)) --tail;
    if ((head + tail) * 2 < std::max(was.size(), now.size())) return std::nullopt;
    const std::size_t was_to = was.size() - tail, now_to = now.size() - tail;
    std::vector<SyntaxSpan> out;
    out.reserve(spans.size());
    for (SyntaxSpan s : spans) {
        if (s.beg > head) s.beg = static_cast<std::uint32_t>(s.beg >= was_to ? s.beg - was_to + now_to : now_to);
        if (s.end > head) s.end = static_cast<std::uint32_t>(s.end >= was_to ? s.end - was_to + now_to : head);
        if (s.end > s.beg) out.push_back(s);
    }
    return out;
}
}  // namespace

Document Document::from(std::string_view text, Lang lang, bool external) {
    return from(std::make_shared<const std::string>(text), lang, external);
}

Document Document::from(std::shared_ptr<const std::string> text, Lang lang, bool external) {
    Document d;
    d.lang_ = lang;
    d.external_ = external;
    d.read_new(std::move(text));
    return d;
}

void Document::read_new(std::shared_ptr<const std::string> whole) {
    const std::string_view text = *whole;
    const bool plain = external_ || (lang_ != Lang::elisp && !language_of(lang_));   // (nothing to lex)
    // Pieces of whole lines: [from[k], from[k + 1]) is where the lines of piece k begin
    // (one may begin at the text's end: the last, when it ends with a newline).
    const std::size_t n = pieces_of(text.size(), 1 << 18), end = text.size() + 1;
    std::vector<std::size_t> from(n + 1, 0);
    from[n] = end;
    for (std::size_t k = 1; k < n; ++k) {
        const std::size_t nl = text.find('\n', std::max(from[k - 1], text.size() / n * k));
        from[k] = nl == std::string_view::npos ? end : nl + 1;
    }
    std::vector<std::uint32_t> id(n + 1, 0);
    at_once(n, [&](std::size_t k) {
        const auto till = std::min(from[k + 1], text.size());
        if (from[k] < end) id[k + 1] = static_cast<std::uint32_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(from[k]), text.begin() + static_cast<std::ptrdiff_t>(till), '\n')) + (from[k + 1] == end);
    });
    id[0] = next_id_;
    for (std::size_t k = 0; k < n; ++k) id[k + 1] += id[k];
    next_id_ = id[n];

    struct Piece { std::vector<std::shared_ptr<Chunk>> chunks; Carry out; };
    std::vector<Piece> pieces(n);
    at_once(n, [&](std::size_t k) {
        Piece& p = pieces[k];
        std::vector<ed::Span> scratch;
        std::uint32_t next = id[k];
        for (std::size_t at = from[k]; at < from[k + 1];) {
            std::array<std::size_t, kChunk + 1> starts;   // of the chunk's lines, and past its last
            std::size_t n = 0;
            for (starts[0] = at; n < kChunk && at < from[k + 1]; starts[++n] = at) at = std::min(text.find('\n', at), text.size()) + 1;
            auto chunk = std::make_shared<Chunk>();
            if (plain) {
                chunk->whole = whole;
                chunk->text = text.substr(starts[0], at - 1 - starts[0]);
                chunk->count = static_cast<int>(n);
                chunk->first_id = next;
                next += static_cast<std::uint32_t>(n);
                p.chunks.push_back(std::move(chunk));
                continue;
            }
            auto block = std::make_shared<Block>();
            block->text = whole;
            block->lines.resize(n);
            chunk->lines.reserve(n);
            for (std::size_t i = 0; i < n; ++i) {
                Line& line = block->lines[i];
                line.text = text.substr(starts[i], starts[i + 1] - 1 - starts[i]);
                line.in = p.out;
                p.out = lex(lang_, line.text, p.out, line.spans, scratch);
                line.out = p.out;
                line.stamp = {next++, 1};
                chunk->lines.emplace_back(block, &line);
            }
            p.chunks.push_back(std::move(chunk));
        }
    });
    // each was lexed as if nothing was open above it: where something is, until it closes
    std::vector<ChunkPtr> chunks;
    std::vector<ed::Span> scratch;
    Carry carry{};
    for (Piece& p : pieces) {
        bool open = !plain;
        for (auto& c : p.chunks) {
            for (std::size_t i = 0; open && i < c->lines.size(); ++i) {
                if (c->lines[i]->in == carry) { open = false; break; }
                auto line = remade(c->lines[i]);
                line->spans.clear();
                line->in = carry;
                line->out = carry = lex(lang_, line->text, carry, line->spans, scratch);
                c->lines[i] = std::move(line);
            }
            chunks.push_back(std::move(c));
        }
        if (!open) carry = p.out;
    }
    set_chunks(chunks);
}

Document Document::reread(std::string_view text) const {
    Document d = *this;
    d.stale_from_.reset();
    d.read(text, *this);
    return d;
}

void Document::read(std::string_view text, const Document& had) {
    // what it had: lines that are as they were are shared, not made again
    std::vector<const std::shared_ptr<const Line>*> old;
    int ahead = 0;   // lines more than it had, from the first after `same_to`
    std::size_t same_to = 0, tail_from = static_cast<std::size_t>(-1);   // (old lines before, and from there on, are the text's first and last)
    old.reserve(static_cast<std::size_t>(had.count_));
    for (const auto& g : *had.groups_)
        for (const auto& c : g->chunks)
            for (const auto& l : c->all()) old.push_back(&l);
    ahead = static_cast<int>(std::ranges::count(text, '\n')) + 1 - had.count_;
    if (ahead != 0) {
        for (std::size_t at = 0; same_to < old.size(); ++same_to) {
            const std::string_view l = (*old[same_to])->text;
            if (text.substr(at, l.size()) != l || (at + l.size() < text.size() && text[at + l.size()] != '\n')) break;
            at += l.size() + 1;
            if (at > text.size()) break;
        }
        tail_from = old.size();
        const std::size_t least = std::max(same_to, static_cast<std::size_t>(std::max(0, static_cast<int>(same_to) - ahead)));
        for (std::size_t end = text.size(); tail_from > least; --tail_from) {
            const std::string_view l = (*old[tail_from - 1])->text;
            if (end < l.size() || text.substr(end - l.size(), l.size()) != l || (end > l.size() && text[end - l.size() - 1] != '\n')) break;
            if (end == l.size()) { --tail_from; break; }
            end -= l.size() + 1;
        }
    }
    const auto was_at = [&](std::size_t i) -> const std::shared_ptr<const Line>* {
        if (ahead == 0) return old[i];
        const auto from_tail = static_cast<std::ptrdiff_t>(i) - ahead;
        if (from_tail >= static_cast<std::ptrdiff_t>(tail_from)) return old[static_cast<std::size_t>(from_tail)];
        return i < tail_from ? old[i] : nullptr;
    };
    std::size_t i = 0;
    std::vector<ChunkPtr> chunks;
    auto chunk = std::make_shared<Chunk>();
    chunk->lines.reserve(kChunk);
    std::vector<ed::Span> scratch;
    Carry carry{};
    for (std::size_t at = 0;;) {
        const std::size_t nl = text.find('\n', at);
        const std::string_view s = text.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
        const auto* was = was_at(i++);
        if (was && (*was)->text == s && (external_ || (*was)->in == carry)) {
            carry = (*was)->out;
            chunk->lines.push_back(*was);
        } else {
            auto line = std::make_shared<Line>();
            line->say(s);
            line->in = carry;
            if (!external_) carry = lex(lang_, s, carry, line->spans, scratch);
            else if (was && !(*was)->spans.empty()) {
                auto kept = carried((*was)->text, s, (*was)->spans);
                line->spans = kept ? std::move(*kept) : colours_of(lang_, s);
            }
            line->out = carry;
            line->stamp = was ? LineStamp{(*was)->stamp.id, (*was)->stamp.version + 1} : LineStamp{next_id_++, 1};
            chunk->lines.push_back(std::move(line));
        }
        if (static_cast<int>(chunk->lines.size()) == kChunk) {
            chunks.push_back(std::move(chunk));
            chunk = std::make_shared<Chunk>();
            chunk->lines.reserve(kChunk);
        }
        if (nl == std::string_view::npos) break;
        at = nl + 1;
    }
    if (!chunk->lines.empty()) chunks.push_back(std::move(chunk));
    set_chunks(chunks);
}

void Document::set_chunks(const std::vector<ChunkPtr>& chunks) {
    std::vector<GroupPtr> groups;
    for (std::size_t i = 0; i < chunks.size(); i += kGroup) {
        const std::size_t end = std::min(chunks.size(), i + kGroup);
        groups.push_back(make_group<Group>(std::vector<ChunkPtr>(chunks.begin() + static_cast<std::ptrdiff_t>(i),
                                                                 chunks.begin() + static_cast<std::ptrdiff_t>(end))));
    }
    set_groups(std::move(groups));
}

Document Document::apply(const TextEdit& e, int* relexed, int lex_through) const {
    if (relexed) *relexed = 0;
    if (!e.changed) return *this;
    const int first = std::clamp(e.first, 0, count_ - 1);
    const int removed_to = std::min(first + e.removed, count_ - 1);   // last old line replaced
    std::uint32_t next_id = next_id_;

    // the new lines: e.lines[first .. first + added], lexed
    std::vector<std::shared_ptr<const Line>> lines;
    lines.reserve(static_cast<std::size_t>(e.added) + 1);
    const Line& old_first = at(first);
    std::vector<ed::Span> scratch;
    Carry carry = old_first.in;
    for (int k = 0; k <= e.added; ++k) {
        auto line = std::make_shared<Line>();
        line->say(e.new_line(k));
        // the line that is the old first line, edited, keeps its id (Enter
        // at column 0 pushes it down: then it's the last new line)
        const bool keeps = k == (e.first_to - first);
        line->stamp = keeps ? LineStamp{old_first.stamp.id, old_first.stamp.version + 1} : LineStamp{next_id++, 1};
        line->in = carry;
        if (!external_) carry = lex(lang_, line->text, carry, line->spans, scratch);
        line->out = carry;
        lines.push_back(std::move(line));
    }
    if (external_) {
        // Lisp colours the new lines (jit-lock); nothing below changes here
        Document d = splice(first, removed_to + 1, std::move(lines));
        d.next_id_ = next_id;
        if (relexed) *relexed = 0;
        return d;
    }
    // the lines below, while their colours change (up to the screen's edge)
    int next = removed_to + 1;
    const int shift = e.added - (removed_to - first);   // old line index + shift = new index
    const int limit_old = lex_through == (1 << 30) ? count_ : std::max(removed_to + 1, lex_through - shift + 1);
    auto tail = relex_tail(removed_to + 1, limit_old, carry, next);
    const int touched = static_cast<int>(lines.size() + tail.size());
    for (auto& l : tail) lines.push_back(std::move(l));
    if (relexed) *relexed = touched;

    Document d = splice(first, next, std::move(lines));
    d.next_id_ = next_id;
    // left stale: the first line whose incoming state we didn't get to check
    const bool stopped = next < count_ && at(next).in != carry;
    std::optional<int> stale = stale_from_;
    if (stale) stale = *stale > removed_to ? *stale + shift : std::min(*stale, first);
    if (stopped) stale = std::min(stale.value_or(1 << 30), next + shift);
    d.stale_from_ = stale;
    return d;
}

std::vector<std::shared_ptr<const Document::Line>> Document::relex_tail(int from, int limit, Carry& carry, int& next) const {
    std::vector<ed::Span> scratch;
    std::vector<std::shared_ptr<const Line>> out;
    next = from;
    while (next < count_ && next < limit) {
        const auto& old = held(next);
        if (old->in == carry) break;   // settled: everything below is still right
        auto line = remade(old);
        line->spans.clear();
        line->in = carry;
        carry = lex(lang_, line->text, carry, line->spans, scratch);
        line->out = carry;
        line->stamp.version += 1;   // same text, new colours
        out.push_back(std::move(line));
        ++next;
    }
    return out;
}

Document Document::lex_more(int budget) const {
    if (!stale_from_ || *stale_from_ >= count_) {
        Document d = *this;
        d.stale_from_.reset();
        return d;
    }
    const int from = *stale_from_;
    Carry carry = from > 0 ? at(from - 1).out : Carry{};
    int next = from;
    auto tail = relex_tail(from, from + budget, carry, next);
    Document d = tail.empty() ? *this : splice(from, next, std::move(tail));
    const bool settled = next >= count_ || at(next).in == carry;
    d.stale_from_ = settled ? std::nullopt : std::optional<int>(next);
    return d;
}

std::vector<std::vector<SyntaxSpan>> Document::lexed(int first, int n) const {
    constexpr int kAbove = 400;
    std::vector<std::vector<SyntaxSpan>> out;
    std::vector<ed::Span> scratch;
    std::vector<SyntaxSpan> spans;
    Carry carry{};
    for (int i = std::max(0, first - kAbove); i < std::min(count_, first + n); ++i) {
        spans.clear();
        carry = lex(lang_, at(i).text, carry, spans, scratch);
        if (i >= first) out.push_back(std::move(spans));
    }
    return out;
}

Document Document::with_external_syntax() const {
    Document d = *this;
    d.external_ = true;
    d.stale_from_.reset();
    return d;
}

Document Document::with_syntax(int first, std::vector<std::vector<SyntaxSpan>> spans) const {
    first = std::max(0, first);
    const int n = std::min(static_cast<int>(spans.size()), count_ - first);
    if (n <= 0) return *this;
    // Only a run of lines that changed is spliced: an unchanged screen of
    // refontified text costs a compare per line and no copy.
    int lo = 0;
    while (lo < n && at(first + lo).spans == spans[static_cast<std::size_t>(lo)]) ++lo;
    if (lo == n) return *this;
    int hi = n;
    while (hi > lo && at(first + hi - 1).spans == spans[static_cast<std::size_t>(hi - 1)]) --hi;
    std::vector<std::shared_ptr<const Line>> lines;
    lines.reserve(static_cast<std::size_t>(hi - lo));
    for (int k = lo; k < hi; ++k) {
        auto line = remade(held(first + k));
        if (line->spans != spans[static_cast<std::size_t>(k)]) {
            line->spans = std::move(spans[static_cast<std::size_t>(k)]);
            line->stamp.version += 1;   // same text, new colours
        }
        lines.push_back(std::move(line));
    }
    return splice(first + lo, first + hi, std::move(lines));
}

Document Document::with_syntax_over(int first, std::vector<std::vector<SyntaxSpan>> over) const {
    first = std::max(0, first);
    const int n = std::min(static_cast<int>(over.size()), count_ - first);
    if (n <= 0) return *this;
    over.resize(static_cast<std::size_t>(n));
    std::vector<ed::Span> scratch;
    std::vector<SyntaxSpan> base, merged;
    for (int k = 0; k < n; ++k) {
        const Line& line = at(first + k);
        auto& runs = over[static_cast<std::size_t>(k)];
        base.clear();
        (void)lex(lang_, line.text, line.in, base, scratch);
        if (runs.empty()) { runs = base; continue; }
        merged.clear();
        const auto put = [&](std::uint32_t a, std::uint32_t z, Syntax sy, std::uint16_t face) {
            if (z <= a) return;
            if (!merged.empty() && merged.back().end == a && merged.back().syntax == sy && merged.back().face == face) merged.back().end = z;
            else merged.push_back({a, z, sy, face});
        };
        std::size_t bi = 0;
        std::uint32_t done = 0;   // what is before here is decided
        const auto base_to = [&](std::uint32_t to) {
            for (; bi < base.size() && base[bi].beg < to; ++bi) {
                put(std::max(base[bi].beg, done), std::min(base[bi].end, to), base[bi].syntax, base[bi].face);
                if (base[bi].end > to) break;
            }
            done = std::max(done, to);
        };
        for (const SyntaxSpan& r : runs) {
            base_to(r.beg);
            std::size_t b = bi;
            for (std::uint32_t p = std::max(r.beg, done); p < r.end;) {
                while (b < base.size() && base[b].end <= p) ++b;
                const bool inside = b < base.size() && base[b].beg <= p;
                const std::uint32_t z = std::min(r.end, b >= base.size() ? r.end : inside ? base[b].end : base[b].beg);
                put(p, z, r.syntax == Syntax::text && inside ? base[b].syntax : r.syntax, r.face);
                p = z;
            }
            done = std::max(done, r.end);
            while (bi < base.size() && base[bi].end <= done) ++bi;
        }
        base_to(static_cast<std::uint32_t>(line.text.size()));
        runs = merged;
    }
    return with_syntax(first, std::move(over));
}

Document Document::splice(int first, int next, std::vector<std::shared_ptr<const Line>> lines) const {
    // Old lines [first, next) become `lines`. Only the chunks that hold them
    // are rebuilt, only the groups holding those chunks are copied, and the
    // root (n/4096 entries) is copied. Everything else is shared.
    Document d = *this;
    const Where w0 = find(first);
    const Where w1 = next < count_ ? find(next) : Where{groups_->size(), 0, 0, count_, count_};
    const auto& groups = *groups_;
    std::vector<std::shared_ptr<const Line>> middle;
    {
        const Chunk& c0 = *groups[w0.group]->chunks[w0.chunk];
        middle.insert(middle.end(), c0.all().begin(), c0.all().begin() + static_cast<std::ptrdiff_t>(w0.index));
    }
    for (auto& l : lines) middle.push_back(std::move(l));
    if (w1.group < groups.size()) {
        const Chunk& c1 = *groups[w1.group]->chunks[w1.chunk];
        middle.insert(middle.end(), c1.all().begin() + static_cast<std::ptrdiff_t>(w1.index), c1.all().end());
    }
    std::vector<ChunkPtr> rechunked;
    for (std::size_t i = 0; i < middle.size(); i += kChunk) {
        auto ch = std::make_shared<Chunk>();
        const std::size_t end = std::min(middle.size(), i + kChunk);
        ch->lines.assign(std::make_move_iterator(middle.begin() + static_cast<std::ptrdiff_t>(i)),
                         std::make_move_iterator(middle.begin() + static_cast<std::ptrdiff_t>(end)));
        rechunked.push_back(std::move(ch));
    }
    std::vector<ChunkPtr> chunks;
    {
        const Group& g0 = *groups[w0.group];
        chunks.insert(chunks.end(), g0.chunks.begin(), g0.chunks.begin() + static_cast<std::ptrdiff_t>(w0.chunk));
    }
    for (auto& c : rechunked) chunks.push_back(std::move(c));
    if (w1.group < groups.size()) {
        const Group& g1 = *groups[w1.group];
        chunks.insert(chunks.end(), g1.chunks.begin() + static_cast<std::ptrdiff_t>(w1.chunk) + 1, g1.chunks.end());
    }
    std::vector<GroupPtr> root;
    root.reserve(groups.size() + 1);
    root.insert(root.end(), groups.begin(), groups.begin() + static_cast<std::ptrdiff_t>(w0.group));
    for (std::size_t i = 0; i < chunks.size(); i += kGroup) {
        const std::size_t end = std::min(chunks.size(), i + kGroup);
        root.push_back(make_group<Group>(std::vector<ChunkPtr>(chunks.begin() + static_cast<std::ptrdiff_t>(i),
                                                               chunks.begin() + static_cast<std::ptrdiff_t>(end))));
    }
    if (w1.group < groups.size()) root.insert(root.end(), groups.begin() + static_cast<std::ptrdiff_t>(w1.group) + 1, groups.end());
    if (root.empty()) {   // everything replaced by nothing: still one empty line
        auto line = std::make_shared<Line>();
        line->stamp = {d.next_id_++, 1};
        auto ch = std::make_shared<Chunk>();
        ch->lines.push_back(std::move(line));
        root.push_back(make_group<Group>(std::vector<ChunkPtr>{std::move(ch)}));
    }
    d.set_groups(std::move(root));
    return d;
}

}  // namespace eemacs::core
