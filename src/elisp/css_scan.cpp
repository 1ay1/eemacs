// eemacs::elisp — the loops of the style-sheet reader (lisp/web/web-css.el)
// that go over every character: finding where a rule or a declaration ends,
// and a rule's declarations as a list.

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

/// Where one of `want` is next in `s` from byte `i`, outside brackets and strings; its end if nowhere.
[[nodiscard]] std::size_t find(std::string_view s, std::size_t i, std::string_view want) {
    const std::size_t n = s.size();
    int depth = 0;
    while (i < n) {
        const char c = s[i];
        if (depth == 0 && want.find(c) != std::string_view::npos) return i;
        if (c == '"' || c == '\'') {
            for (++i; i < n && s[i] != c; ++i)
                if (s[i] == '\\') ++i;
            ++i;
        } else if (c == '\\') i += 2;
        else {
            if (c == '(' || c == '[' || c == '{') ++depth;
            else if ((c == ')' || c == ']' || c == '}') && depth > 0) --depth;
            ++i;
        }
    }
    return n;
}
[[nodiscard]] std::string_view trim(std::string_view s) {
    const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; };
    while (!s.empty() && blank(s.front())) s.remove_prefix(1);
    while (!s.empty() && blank(s.back())) s.remove_suffix(1);
    return s;
}
[[nodiscard]] Value text(std::string_view s, bool wide) {
    if (wide) {
        wide = false;
        for (const char c : s) wide = wide || (static_cast<unsigned char>(c) & 0x80) != 0;
    }
    return el::make_string(s, wide);
}
[[nodiscard]] std::int64_t chars(std::string_view s, std::size_t bytes, bool wide) {
    if (!wide) return static_cast<std::int64_t>(bytes);
    std::int64_t n = 0;
    for (std::size_t i = 0; i < bytes; ++i) n += (static_cast<unsigned char>(s[i]) & 0xC0) != 0x80;
    return n;
}

} // namespace

using namespace el;

EL_INIT(css_scan) {

// (S I CHARS): `wc--find'
DEFUN("eemacs--css-find", (Str s, Value index, Str want) -> Value {
    const std::int64_t at0 = fixnump(index) ? std::max<std::int64_t>(0, xfixnum(index)) : 0;
    const std::int64_t* const i = &at0;
    const std::string_view b = s->sv();
    const bool wide = s->multibyte();
    const auto from = static_cast<std::size_t>(wide ? string_char_to_byte(s.value(), std::min<std::int64_t>(*i, s->size)) : std::min<std::int64_t>(*i, s->size));
    const std::size_t at = find(b, from, want->sv());
    return make_fixnum(wide ? *i + chars(b.substr(from), at - from, true) : static_cast<std::int64_t>(at));
});
// (S): `wc-parse-declarations', ((NAME VALUE IMPORTANT)...)
DEFUN("eemacs--css-declarations", (Str str) -> Value {
    const std::string_view s = str->sv();
    const bool wide = str->multibyte();
    Value head = Qnil, tail = Qnil;
    GcRoot keep(head);
    std::string lower;
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t e = find(s, i, ";");
        const std::string_view part = s.substr(i, e - i);
        i = e + 1;
        const std::size_t colon = part.find(':');
        if (colon == std::string_view::npos) continue;
        const std::string_view name = trim(part.substr(0, colon));
        std::string_view value = trim(part.substr(colon + 1));
        bool important = false;
        if (value.size() >= 10) {   // ! important, at its end
            const std::string_view last = value.substr(value.size() - 9);
            bool is = true;
            for (std::size_t k = 0; k < 9; ++k) is = is && (last[k] | 32) == "important"[k];
            if (is) {
                const std::string_view before = trim(value.substr(0, value.size() - 9));
                if (!before.empty() && before.back() == '!') {
                    important = true;
                    value = trim(before.substr(0, before.size() - 1));
                }
            }
        }
        const bool custom = name.starts_with("--");
        if (name.empty() || (value.empty() && !custom)) continue;
        Value n = Qnil;
        if (custom) n = text(name, wide);
        else {
            lower.assign(name);
            for (char& c : lower)
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
            n = text(lower, wide);
        }
        const Value cell = cons(list3(n, text(value, wide), boolv(important)), Qnil);
        if (nilp(head)) head = keep.v = cell;
        else xcons(tail)->cdr = cell;
        tail = cell;
    }
    return head;
});

} // EL_INIT

} // namespace eemacs::elisp
