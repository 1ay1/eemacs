// eemacs::elisp — a text's words for its lines, natively.
// web-layout.el's wl--split-text, asked for every text of a page each time
// it is laid out: the same list (strings, `space', `newline', `break',
// (space . STRING)) from one walk over the bytes.

#include <cstdint>
#include <string>
#include <string_view>

#include "gc/heap.hpp"
#include "prims/defun.hpp"

namespace eemacs::elisp {

namespace {

using el::Value;

struct Names {
#define X(id, text) Value id = el::intern(text);
    X(pre, "pre") X(pre_wrap, "pre-wrap") X(pre_line, "pre-line") X(break_spaces, "break-spaces") X(nowrap, "nowrap")
    X(newline, "newline") X(space, "space") X(break_, "break") X(l_split, "wl--split-text/lisp") X(l_match, "string-match-p")
#undef X
};
[[nodiscard]] const Names& N() {
    static const Names n;
    return n;
}

/// The character at byte `i` of `s` and how many bytes it takes; 0 bytes: not one this file reads.
struct Char { std::uint32_t c; std::size_t n; };
[[nodiscard]] Char char_at(std::string_view s, std::size_t i) {
    const auto b = [&](std::size_t k) { return static_cast<std::uint32_t>(static_cast<unsigned char>(s[k])); };
    const std::uint32_t x = b(i);
    if (x < 0x80) return {x, 1};
    if (x >= 0xc2 && x < 0xe0 && i + 1 < s.size()) return {((x & 0x1f) << 6) | (b(i + 1) & 0x3f), 2};
    if (x >= 0xe0 && x < 0xf0 && i + 2 < s.size()) return {((x & 0x0f) << 12) | ((b(i + 1) & 0x3f) << 6) | (b(i + 2) & 0x3f), 3};
    if (x >= 0xf0 && x < 0xf5 && i + 3 < s.size()) return {((x & 0x07) << 18) | ((b(i + 1) & 0x3f) << 12) | ((b(i + 2) & 0x3f) << 6) | (b(i + 3) & 0x3f), 4};
    return {0, 0};
}
[[nodiscard]] bool breaker(std::uint32_t d) { return d == '-' || d == 0x200b || d == 0xad || d == 0x2010 || d == 0x2013 || d == 0x2014; }
[[nodiscard]] bool wide(std::uint32_t d) { return d >= 0x3000 && d <= 0xd7a3; }
[[nodiscard]] bool breakable(std::uint32_t d) { return breaker(d) || (d >= 0x3000 && d <= 0x9fff) || (d >= 0xac00 && d <= 0xd7a3); }

struct Unreadable {};

class Splitter {
public:
    Splitter(Value text, Value ws) : text_(el::xstring(text)->sv()), multibyte_(el::xstring(text)->multibyte()) {
        const Names& n = N();
        keep_ = ws == n.pre || ws == n.pre_wrap || ws == n.break_spaces;
        lines_ = keep_ || ws == n.pre_line;
        whole_ = ws == n.nowrap || ws == n.pre;
    }
    [[nodiscard]] Value run() {
        const std::string_view s = text_;
        std::size_t i = 0;
        const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; };
        while (i < s.size()) {
            const char c = s[i];
            if (lines_ && c == '\n') {
                push(N().newline);
                ++i;
            } else if (keep_ && (c == ' ' || c == '\t')) {
                std::string kept;
                for (; i < s.size() && (s[i] == ' ' || s[i] == '\t'); ++i) kept += s[i] == '\t' ? "        " : " ";
                const el::GcRoot str(string(kept));
                push(el::cons(N().space, str.v));
            } else if (blank(c)) {
                while (i < s.size() && blank(s[i]) && !(lines_ && s[i] == '\n')) ++i;
                push(N().space);
            } else {
                std::size_t e = i;
                while (e < s.size() && !(s[e] == ' ' || s[e] == '\t' || s[e] == '\n' || (!lines_ && (s[e] == '\r' || s[e] == '\f')))) ++e;
                word(s.substr(i, e - i));
                i = e;
            }
        }
        // (the list was made last first)
        Value out = Qnil;
        for (Value l = out_.v; el::consp(l);) {
            const Value next = el::XCDR(l);
            el::xcons(l)->cdr = out;
            out = l;
            l = next;
        }
        out_.v = out;
        return out;
    }

private:
    [[nodiscard]] Value string(std::string_view bytes) const { return el::make_string(bytes, multibyte_); }
    void push(Value v) {
        const el::GcRoot keep(v);
        out_.v = el::cons(v, out_.v);
    }

    /// One word: whole, or in the pieces it may be broken into.
    void word(std::string_view w) {
        bool plain = whole_;
        if (!plain) {
            plain = true;
            for (std::size_t k = 0; k < w.size() && plain;) {
                if (static_cast<unsigned char>(w[k]) < 0x80) {
                    plain = w[k] != '-';
                    ++k;
                    continue;
                }
                if (!multibyte_) throw Unreadable{};
                const Char ch = char_at(w, k);
                if (ch.n == 0) throw Unreadable{};
                plain = !breakable(ch.c);
                k += ch.n;
            }
        }
        if (plain) return push(string(w));
        std::size_t from = 0, before = 0;   // (bytes: where the piece starts, where the character before this one is)
        bool first = true;
        for (std::size_t k = 0; k < w.size();) {
            const Char ch = char_at(w, k);
            if (ch.n == 0) throw Unreadable{};
            const std::size_t after = k + ch.n;
            const bool more = after < w.size();
            bool here = wide(ch.c) && more;
            if (!here && breaker(ch.c) && !first && more) {
                const char next = w[after];
                here = !(next >= '0' && next <= '9') || alnum(w.substr(before, k - before));
            }
            if (here) {
                std::string piece;
                for (std::size_t j = from; j < after;) {
                    const Char x = char_at(w, j);
                    if (x.c != 0xad && x.c != 0x200b) piece.append(w.substr(j, x.n));
                    j += x.n;
                }
                push(string(piece));
                push(N().break_);
                from = after;
            }
            before = k;
            first = false;
            k = after;
        }
        if (from < w.size()) push(string(w.substr(from)));
    }
    /// [[:alnum:]] of one character.
    [[nodiscard]] bool alnum(std::string_view ch) const {
        if (ch.size() == 1) {
            const char c = ch[0];
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        }
        const el::GcRoot rx(el::make_string("[[:alnum:]]", false));
        Value args[] = {rx.v, string(ch)};
        return !el::nilp(el::funcall(N().l_match, args, 2));
    }

    std::string_view text_;
    bool multibyte_;
    bool keep_ = false, lines_ = false, whole_ = false;
    el::GcRoot out_{Qnil};
};

} // namespace

using namespace el;

EL_INIT(web_text) {

// TEXT as words for a line under white-space WS: strings, `space' for a place to break, `newline'...
DEFUN("eemacs--web-split-text", (Value text, Value ws) -> Value {
    if (stringp(text)) {
        try {
            return Splitter(text, ws).run();
        } catch (const Unreadable&) {}
    }
    Value args[] = {text, ws};
    return funcall(N().l_split, args, 2);
});

} // EL_INIT

} // namespace eemacs::elisp
