// eemacs::elisp — the HTML reader's walk over a tag, natively.
// web-html.el's wh-run met every tag with three regexps, a `downcase', an
// `intern' and a `substring' for its name and each of its attributes; a page
// is tens of thousands of them. This is the same reading (wh--attributes,
// to the letter) in one walk over the bytes.

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include "gc/heap.hpp"
#include "prims/defun.hpp"

namespace el {
int64_t string_char_to_byte(Value s, int64_t idx);
}

namespace eemacs::elisp {

namespace {

using el::Value;

[[nodiscard]] constexpr bool blank(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

[[nodiscard]] Value text(std::string_view s, bool wide) {
    if (wide) {
        wide = false;
        for (const char c : s) wide = wide || (static_cast<unsigned char>(c) & 0x80) != 0;
    }
    return el::make_string(s, wide);
}

/// The symbol of a tag's or an attribute's name: lower case. (Letters beyond ASCII are `downcase''s to lower.)
[[nodiscard]] Value name_symbol(std::string_view s, bool wide, std::string& buf) {
    bool ascii = true;
    buf.assign(s);
    for (char& c : buf) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        else if ((static_cast<unsigned char>(c) & 0x80) != 0) ascii = false;
    }
    if (ascii) return el::intern(buf);
    static const Value downcase = el::intern("downcase"), intern = el::intern("intern");
    return el::funcall_lisp(intern, {el::funcall_lisp(downcase, {text(s, wide)})});
}

} // namespace

using namespace el;

EL_INIT(html_scan) {

// (S I): the tag whose `<' is at I, a letter or `/' and a letter after it:
// (NAME ATTRIBUTES END CLOSED), ATTRIBUTES ((NAME . VALUE)...) with their
// character references meant, END where the text goes on, CLOSED: it ended
// with />. An end tag: (NAME nil END nil). nil: no tag there.
DEFUN("eemacs--html-tag", (Str str, Value index) -> Value {
    if (!fixnump(index) || xfixnum(index) < 0 || xfixnum(index) >= str->size) return Qnil;
    std::string_view s = str->sv();
    const bool wide = str->multibyte();
    const std::size_t n = s.size();
    const auto from = static_cast<std::size_t>(wide ? string_char_to_byte(str.value(), xfixnum(index)) : xfixnum(index));
    if (from + 1 >= n || s[from] != '<') return Qnil;
    const bool end = s[from + 1] == '/';
    const std::size_t p = from + (end ? 2 : 1);
    std::size_t k = p;
    while (k < n && !blank(s[k]) && s[k] != '/' && s[k] != '>') ++k;
    if (k == p) return Qnil;
    std::string buf;
    const Value tag = name_symbol(s.substr(p, k - p), wide, buf);
    s = str->sv();
    const auto place = [&](std::size_t byte) {
        std::int64_t c = xfixnum(index);
        if (!wide) return make_fixnum(c + static_cast<std::int64_t>(byte - from));
        for (std::size_t i = from; i < byte; ++i) c += (static_cast<unsigned char>(s[i]) & 0xC0) != 0x80;
        return make_fixnum(c);
    };
    if (end) {
        const std::size_t g = s.find('>', k);
        return cons(tag, cons(Qnil, cons(place(g == std::string_view::npos ? n : g + 1), cons(Qnil, Qnil))));
    }
    static const Value decode = el::intern("wh-decode");
    Value head = Qnil, tail = Qnil;
    GcRoot keep(head);
    bool closed = false;
    for (;;) {
        std::size_t w = k;
        while (w < n && (blank(s[w]) || s[w] == '/')) ++w;
        closed = w > k && s[w - 1] == '/';
        k = w;
        if (k >= n) break;
        if (s[k] == '>') {
            ++k;
            break;
        }
        const std::size_t a = k;
        if (s[k] == '=') ++k;
        while (k < n && !blank(s[k]) && s[k] != '/' && s[k] != '>' && s[k] != '=') ++k;
        const std::size_t a_end = k;
        std::size_t v0 = 0, v1 = 0;   // the value's bytes
        std::size_t v = k;
        while (v < n && blank(s[v])) ++v;
        if (v < n && s[v] == '=') {
            ++v;
            while (v < n && blank(s[v])) ++v;
            k = v;
            if (k < n && (s[k] == '"' || s[k] == '\'')) {
                std::size_t q = s.find(s[k], k + 1);
                if (q == std::string_view::npos) q = n;
                v0 = k + 1, v1 = q;
                k = std::min(n, q + 1);
            } else {
                std::size_t q = k;
                while (q < n && !blank(s[q]) && s[q] != '>') ++q;
                v0 = k, v1 = q;
                k = q;
            }
        }
        const Value name = name_symbol(s.substr(a, a_end - a), wide, buf);
        s = str->sv();
        bool have = false;
        for (Value l = head; consp(l) && !have; l = XCDR(l)) have = XCAR(XCAR(l)) == name;
        if (have) continue;
        const std::string_view value = s.substr(v0, v1 - v0);
        Value val = text(value, wide);
        if (value.find('&') != std::string_view::npos) {
            val = el::funcall_lisp(decode, {val, Qt});
            s = str->sv();
        }
        const Value cell = cons(cons(name, val), Qnil);
        if (nilp(head)) head = keep.v = cell;
        else xcons(tail)->cdr = cell;
        tail = cell;
    }
    return cons(tag, cons(head, cons(place(k), cons(boolv(closed), Qnil))));
});

// (S FROM NAME): where `</NAME' and then a blank, `/' or `>' is next in S from
// FROM, in letters of either case: the end of a script's or a style sheet's
// text (megabytes of it, which a regexp read a character at a time). nil: nowhere.
DEFUN("eemacs--html-end-of", (Str str, Value from, Str name) -> Value {
    if (!fixnump(from) || xfixnum(from) < 0 || xfixnum(from) > str->size) return Qnil;
    const std::string_view s = str->sv(), want = name->sv();
    const bool wide = str->multibyte();
    const std::size_t n = s.size();
    const auto start = static_cast<std::size_t>(wide ? string_char_to_byte(str.value(), xfixnum(from)) : xfixnum(from));
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    for (std::size_t i = start; i < n;) {
        const std::size_t lt = s.find('<', i);
        if (lt == std::string_view::npos || lt + 2 + want.size() >= n) break;
        i = lt + 1;
        if (s[lt + 1] != '/') continue;
        bool same = true;
        for (std::size_t k = 0; k < want.size() && same; ++k) same = lower(s[lt + 2 + k]) == lower(want[k]);
        const char after = s[lt + 2 + want.size()];
        if (!same || !(blank(after) || after == '/' || after == '>')) continue;
        std::int64_t c = xfixnum(from);
        if (!wide) return make_fixnum(c + static_cast<std::int64_t>(lt - start));
        for (std::size_t b = start; b < lt; ++b) c += (static_cast<unsigned char>(s[b]) & 0xC0) != 0x80;
        return make_fixnum(c);
    }
    return Qnil;
});

} // EL_INIT

} // namespace eemacs::elisp
