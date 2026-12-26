// eemacs::elisp — JavaScript's own library, natively: what scripts call all
// the time (keys, Object.assign, the array and string methods, Map, JSON).
// Each is the function of the same name in web-js.el / web-js-lib.el, whose
// usual cases are done here; for the others it calls that function as it is
// in Lisp (NAME/lisp), so what a script sees is the same either way.

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "js_rt.hpp"
#include "prims/strings.hpp"

namespace eemacs::elisp {

namespace js {

using el::GcVec;
using el::Rest;

namespace {

[[nodiscard]] Value arg(Rest r, std::int64_t i) { return r.n > i ? r[i] : Qnil; }
[[nodiscard]] Value call_slow(Value f, Value self, Rest r) {
    if (r.n < 16) {
        std::array<Value, 17> a{};
        a[0] = self;
        for (std::int64_t i = 0; i < r.n; ++i) a[static_cast<std::size_t>(i) + 1] = r[i];
        return el::funcall(f, a.data(), r.n + 1);
    }
    GcVec v;
    v.push_back(self);
    for (std::int64_t i = 0; i < r.n; ++i) v.push_back(r[i]);
    return el::funcall(f, v.data(), static_cast<std::int64_t>(v.size()));
}
[[nodiscard]] bool has_prop(Value sym, Value prop) { return !el::nilp(el::xsymbol(sym)->plist) && !el::nilp(el::get(sym, prop)); }
[[nodiscard]] bool ascii(std::string_view s) {
    for (const char c : s)
        if (static_cast<unsigned char>(c) >= 0x80) return false;
    return true;
}
/// A string kept for good (what Lisp has as a literal).
[[nodiscard]] Value literal(const char* text) {
    auto* v = new Value(el::make_string(text, false));
    el::staticpro(v);
    return *v;
}
[[nodiscard]] Value decimal(std::int64_t i) {
    std::array<char, 24> b{};
    const auto e = std::to_chars(b.data(), b.data() + b.size(), i).ptr;
    return el::make_string(std::string_view(b.data(), static_cast<std::size_t>(e - b.data())), false);
}

/// wjs-number-string of a float.
[[nodiscard]] std::string number_text(double n) {
    if (std::isnan(n)) return "NaN";
    if (std::isinf(n)) return n > 0 ? "Infinity" : "-Infinity";
    if (n == 0) return "0";
    std::array<char, 48> b{};
    const char* const end = std::to_chars(b.data(), b.data() + b.size(), std::fabs(n), std::chars_format::scientific).ptr;
    std::string digits;
    const char* p = b.data();
    digits.push_back(*p++);
    if (p < end && *p == '.')
        for (++p; p < end && *p != 'e'; ++p) digits.push_back(*p);
    const int point = 1 + std::atoi(p + 1);
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    const int k = static_cast<int>(digits.size());
    std::string out = n < 0 ? "-" : "";
    if (k <= point && point <= 21) out += digits + std::string(static_cast<std::size_t>(point - k), '0');
    else if (0 < point && point < 22) out += digits.substr(0, static_cast<std::size_t>(point)) + "." + digits.substr(static_cast<std::size_t>(point));
    else if (-6 < point && point < 1) out += "0." + std::string(static_cast<std::size_t>(-point), '0') + digits;
    else {
        out += digits[0];
        if (k > 1) out += "." + digits.substr(1);
        out += point - 1 < 0 ? "e-" : "e+";
        out += std::to_string(std::abs(point - 1));
    }
    return out;
}
} // namespace

/// wjs-string of what is no object, or nil when Lisp has to say.
[[nodiscard]] Value text_of(Value v) {
    static const Value undefined = literal("undefined"), yes = literal("true"), no = literal("false"), null = literal("null");
    if (el::stringp(v)) return v;
    if (el::fixnump(v)) {
        const std::int64_t i = el::xfixnum(v);
        return i >= -kWhole && i <= kWhole ? decimal(i) : el::make_string(number_text(static_cast<double>(i)), false);
    }
    if (el::floatp(v)) return el::make_string(number_text(el::xfloat(v)), false);
    if (el::nilp(v)) return undefined;
    if (v == Qt) return yes;
    if (v == N().false_) return no;
    if (v == N().null) return null;
    return Qnil;
}

namespace {

/// wjs-integer where that is plain; false when Lisp has to say.
[[nodiscard]] bool integer(Value v, bool has_default, std::int64_t dflt, std::int64_t& out) {
    if (el::fixnump(v)) {
        out = el::xfixnum(v);
        return true;
    }
    if (el::nilp(v)) {
        out = has_default ? dflt : 0;
        return true;
    }
    if (el::floatp(v)) {
        const double d = el::xfloat(v);
        out = std::isnan(d) ? 0 : d > -1e18 && d < 1e18 ? static_cast<std::int64_t>(std::trunc(d)) : d > 0 ? el::MOST_POSITIVE_FIXNUM : el::MOST_NEGATIVE_FIXNUM;
        return true;
    }
    return false;
}
/// wjs--at: where in something `len` long `v` points, counted from the end when below zero.
[[nodiscard]] bool at(Value v, std::int64_t len, std::int64_t dflt, std::int64_t& out) {
    std::int64_t i = 0;
    if (!integer(v, true, dflt, i)) return false;
    out = i < 0 ? std::max<std::int64_t>(0, len + i) : std::min(i, len);
    return true;
}

// ── text ────────────────────────────────────────────────────────────────

/// Text put together from strings, as Lisp's `concat' would.
struct Text {
    std::string bytes;
    bool multibyte = false, raw = false;
    void add(Value s) {
        const auto* x = el::xstring(s);
        if (x->multibyte()) multibyte = true;
        else if (!raw && !ascii(x->sv())) raw = true;
        bytes.append(x->sv());
    }
    void add(std::string_view plain) { bytes.append(plain); }
    /// Bytes that are no characters next to characters: only Lisp knows what that comes to.
    [[nodiscard]] bool mixed() const { return multibyte && raw; }
    [[nodiscard]] Value make() const { return el::make_string(bytes, multibyte); }
};
/// A string where a character is a byte.
[[nodiscard]] bool narrow(const el::String* s) { return s->nbytes() == s->size; }
/// The byte `n` characters after byte `at` of `b`.
[[nodiscard]] std::size_t advance(std::string_view b, std::size_t at, std::int64_t n) {
    for (; n > 0 && at < b.size(); --n)
        for (++at; at < b.size() && (static_cast<unsigned char>(b[at]) & 0xC0) == 0x80; ++at) {}
    return at;
}
/// The byte the `i`th character of string `v` begins at: Lisp's own way, which remembers where it last was in a long text.
[[nodiscard]] std::size_t byte_at(Value v, std::int64_t i) {
    const auto* s = el::xstring(v);
    return narrow(s) ? static_cast<std::size_t>(i) : static_cast<std::size_t>(el::string_char_to_byte(v, i));
}
[[nodiscard]] std::int64_t chars_in(std::string_view b) {
    std::int64_t n = 0;
    for (const char c : b) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}
/// Characters `i` to `j` of `s` (`substring'), `i` <= `j`, both in it.
[[nodiscard]] Value part(Value s, std::int64_t i, std::int64_t j) {
    const auto* x = el::xstring(s);
    if (i == 0 && j == x->size) return s;
    const std::size_t a = byte_at(s, i), b = narrow(x) ? static_cast<std::size_t>(j) : j - i < 64 ? advance(x->sv(), a, j - i) : byte_at(s, j);
    return el::make_string(x->sv().substr(a, b - a), x->multibyte());
}
[[nodiscard]] Value empty() {
    static const Value e = literal("");
    return e;
}
/// Can `needle` be looked for in `hay` byte by byte?
[[nodiscard]] bool searchable(const el::String* hay, const el::String* needle) { return hay->multibyte() == needle->multibyte() || ascii(needle->sv()); }
/// Where `needle` is in `hay` from character `from` on, as a character's number; -1 for nowhere.
[[nodiscard]] std::int64_t search(Value text, const el::String* needle, std::int64_t from) {
    const auto* hay = el::xstring(text);
    const std::string_view h = hay->sv();
    const std::size_t begin = byte_at(text, from), at = h.find(needle->sv(), begin);
    if (at == std::string_view::npos) return -1;
    if (narrow(hay)) return static_cast<std::int64_t>(at);
    const std::int64_t ci = from + chars_in(h.substr(begin, at - begin));
    if (hay->size > 64) el::note_string_position(text, ci, static_cast<std::int64_t>(at));
    return ci;
}

// ── keys ────────────────────────────────────────────────────────────────

/// wjs--index: the index a name is, or -1.
[[nodiscard]] std::int64_t index_of(std::string_view s) {
    if (s.empty() || s.size() >= 10 || (s.size() > 1 && s[0] == '0')) return -1;
    std::int64_t v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return -1;
        v = v * 10 + (c - '0');
    }
    return v;
}
[[nodiscard]] Value as_name(Value k) {
    if (!el::fixnump(k)) return k;
    std::array<char, 24> b{};
    const auto e = std::to_chars(b.data(), b.data() + b.size(), el::xfixnum(k)).ptr;
    return el::intern(std::string_view(b.data(), static_cast<std::size_t>(e - b.data())));
}
/// wjs-key-value: key `k` as a script sees it.
[[nodiscard]] Value key_value(Value k) {
    if (el::fixnump(k)) return decimal(el::xfixnum(k));
    return has_prop(k, N().symbol) ? k : el::xsymbol(k)->name;
}
[[nodiscard]] Value holder_of(Value f) { return el::hash_table_get(el::symbol_value(N().functions), f, Qnil); }
[[nodiscard]] Value proto_of(Value o) {
    if (el::recordp(o)) return items(o)[1];
    if (!function_p(o)) return Qnil;
    const Value h = holder_of(o);
    return el::nilp(h) ? prototype(N().Function) : items(h)[1];
}

struct Keys {
    GcVec* out;
    std::vector<std::int64_t> indexes;
    bool hidden, symbols;
};
void take_key(void* ctx, Value k, Value v) {
    auto& c = *static_cast<Keys*>(ctx);
    if (!el::symbolp(k)) return;
    if (has_prop(k, N().symbol) != c.symbols || has_prop(k, N().private_)) return;
    if (!c.hidden && slot_p(v) && (el::xfixnum(items(v)[4]) & 1) == 0) return;
    const std::string_view name = el::symbol_name(k);
    if (!c.symbols)
        if (const std::int64_t i = index_of(name); i >= 0) {
            c.indexes.push_back(i);
            return;
        }
    if (!name.empty() && name[0] == '#') return;
    c.out->push_back(k);
}
/// wjs-own-keys: `o`'s own keys in order, added to `out`; false when Lisp has to say.
[[nodiscard]] bool own_keys(Value o, bool hidden, bool symbols, GcVec& out) {
    const Names& n = N();
    Value h = o;
    if (function_p(o)) {
        if (hidden) return false;
        h = holder_of(o);
        if (el::nilp(h)) return true;
    }
    if (el::stringp(h)) return false;
    if (!el::recordp(h)) return true;
    if (items(h)[0] != n.js || size_of(h) < 7 || !el::nilp(items(h)[5])) return false;
    if (!symbols) {
        std::int64_t len = 0;
        if (size_of(h) == 8 && el::fixnump(items(h)[7])) len = el::xfixnum(items(h)[7]);
        else if (items(h)[3] == n.String && el::stringp(items(h)[4])) len = el::xstring(items(h)[4])->size;
        for (std::int64_t i = 0; i < len; ++i) out.push_back(el::make_fixnum(i));
    }
    const std::size_t base = out.size();
    Keys c{&out, {}, hidden, symbols};
    const Value props = items(h)[2];
    if (el::hashtablep(props)) el::hash_table_each(props, take_key, &c);
    else
        for (Value l = props; el::consp(l) && el::consp(el::XCDR(l)); l = el::XCDR(el::XCDR(l))) take_key(&c, el::XCAR(l), el::XCAR(el::XCDR(l)));
    if (!c.indexes.empty()) {
        std::sort(c.indexes.begin(), c.indexes.end());
        std::vector<Value> first;
        first.reserve(c.indexes.size());
        for (const std::int64_t i : c.indexes) first.push_back(el::make_fixnum(i));
        out.insert(out.begin() + static_cast<std::ptrdiff_t>(base), first.begin(), first.end());
    }
    return true;
}
/// The same, from Lisp where it has to be.
void keys_of(Value o, bool hidden, bool symbols, GcVec& out) {
    static const Value slow = el::intern("wjs-own-keys/lisp");
    const std::size_t had = out.size();
    if (own_keys(o, hidden, symbols, out)) return;
    out.resize(had);
    for (Value l = lisp(slow, o, hidden ? Qt : Qnil, symbols ? Qt : Qnil); el::consp(l); l = el::XCDR(l)) out.push_back(el::XCAR(l));
}
[[nodiscard]] Value list_of(const GcVec& v, std::size_t from = 0) {
    Value l = Qnil;
    for (std::size_t i = v.size(); i-- > from;) l = el::cons(v[i], l);
    return l;
}
/// wjs-define: `o`'s own `k` is `v`, whatever `o` inherits.
void define(Value o, Value k, Value v) {
    static const Value slow = el::intern("wjs-define");
    if (el::fixnump(k) && array_p(o)) (void)put_el(o, k, v);
    else if (el::recordp(o) && items(o)[0] == N().js) put_raw(o, as_name(k), v);
    else (void)lisp(slow, o, k, v);
}
/// wjs-own-p for a key that is one already: 1 yes, 0 no, -1 when Lisp has to say.
[[nodiscard]] int own_p(Value o, Value k) {
    const Names& n = N();
    if (function_p(o)) {
        const Value h = holder_of(o), name = as_name(k);
        if (!el::nilp(h) && own(h, name, none()) != none()) return 1;
        return name == n.prototype || name == n.name || name == n.length ? -1 : 0;
    }
    if (el::stringp(o)) return k == n.length || (el::fixnump(k) && el::xfixnum(k) >= 0 && el::xfixnum(k) < el::xstring(o)->size);
    if (!el::recordp(o)) return 0;
    if (items(o)[0] != n.js || size_of(o) < 7 || !el::nilp(items(o)[5])) return -1;
    if (size_of(o) == 8) {
        if (el::fixnump(k)) return el::fixnump(items(o)[7]) ? el::xfixnum(k) >= 0 && el::xfixnum(k) < el::xfixnum(items(o)[7]) : -1;
        if (k == n.length) return 1;
    }
    return own(o, as_name(k), none()) != none();
}
/// A value as a key (wjs-key-of), or nil when Lisp has to say.
[[nodiscard]] Value key_of(Value v) { return el::fixnump(v) ? v : plain_key(v); }

// ── arrays ──────────────────────────────────────────────────────────────

/// The elements of array `a` where they can be read as they are.
[[nodiscard]] bool elements(Value a, Value*& p, std::int64_t& n) {
    if (!array_p(a)) return false;
    const Value data = items(a)[4], len = items(a)[7];
    if (!el::vectorp(data) || !el::fixnump(len)) return false;
    n = el::xfixnum(len);
    if (n < 0 || static_cast<std::uint64_t>(n) > size_of(data)) return false;
    p = items(data);
    return true;
}
/// Element `i` of `a` as it is now, while there is one (a function called for each may have changed `a`).
[[nodiscard]] bool element(Value a, std::int64_t i, Value& x) {
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!elements(a, p, n) || i >= n) return false;
    x = p[i];
    return true;
}
/// wjs--species: array `a`, made of `self` by one of its methods, as `self`'s constructor has its like made.
[[nodiscard]] Value species(Value self, Value a) {
    static const Value slow = el::intern("wjs--species");
    if (!array_p(self) || (el::nilp(items(self)[2]) && items(self)[1] == prototype(N().Array))) return a;
    return lisp(slow, self, a);
}
[[nodiscard]] bool same_zero(Value a, Value b) { return same(a, b) || (el::floatp(a) && el::floatp(b) && std::isnan(el::xfloat(a)) && std::isnan(el::xfloat(b))); }
/// `k` in `o` or what it inherits from, found without running anything of the script's; false when that can't be.
[[nodiscard]] bool quiet(Value o, Value k, Value& out) {
    const Value no = none();
    for (Value p = o; !el::nilp(p); p = items(p)[1]) {
        if (!el::recordp(p) || items(p)[0] != N().js || !el::nilp(items(p)[5])) return false;
        const Value v = own(p, k, no);
        if (v == no) continue;
        if (!slot_p(v)) out = v;
        else if (el::nilp(items(v)[2])) out = items(v)[1];
        else return false;
        return true;
    }
    out = Qnil;
    return true;
}
/// f(that, a, b...) for the functions a method is given.
template <class... A> [[nodiscard]] Value call(Value f, A... a) {
    Value args[] = {a...};
    return el::funcall(f, args, sizeof...(A));
}

} // namespace
} // namespace js

using namespace el;
using namespace js;

// A method: `self` and what it is given; `lispy()` is the same in Lisp.
#define EEMACS_JS_METHOD(NAME, ...)                                                                                                         \
    DEFUN("eemacs--js:" NAME, (Value self, Rest r) -> Value {                                                                                \
        static const Value slow = intern("eemacs--js:" NAME "/lisp");                                                                        \
        [[maybe_unused]] const auto lispy = [&]() { return call_slow(slow, self, r); };                                                      \
        __VA_ARGS__                                                                                                                          \
    });

EL_INIT(js_lib_core) {

DEFUN("eemacs--js-own-keys", (Value o, Opt<Value> hidden, Opt<Value> symbols) -> Value {
    static const Value slow = intern("wjs-own-keys/lisp");
    const bool h = hidden && !nilp(*hidden), s = symbols && !nilp(*symbols);
    GcVec out;
    return own_keys(o, h, s, out) ? list_of(out) : lisp(slow, o, h ? Qt : Qnil, s ? Qt : Qnil);
});
DEFUN("eemacs--js-for-in-keys", (Value o) -> Value {
    static const Value slow = intern("wjs-for-in-keys/lisp");
    if (nothing(o)) return Qnil;
    if (!object_p(o)) return lisp(slow, o);
    GcVec ks, out;
    std::vector<std::uint64_t> seen;
    for (Value p = o; !nilp(p); p = proto_of(p)) {
        ks.clear();
        if (!own_keys(p, false, false, ks)) return lisp(slow, o);
        for (const Value k : ks) {
            if (std::find(seen.begin(), seen.end(), k.bits) != seen.end()) continue;
            seen.push_back(k.bits);
            out.push_back(k);
        }
    }
    Value l = Qnil;
    for (std::size_t i = out.size(); i-- > 0;) l = cons(key_value(out[i]), l);
    return l;
});
DEFUN("eemacs--js-copy-props", (Value to, Value from) -> Value {
    static const Value slow = intern("wjs-copy-props/lisp");
    if (nothing(from) || from == Qt || from == N().false_ || numberp(from)) return to;
    GcVec ks;
    if (!own_keys(from, false, false, ks) || !own_keys(from, false, true, ks)) return lisp(slow, to, from);
    for (std::size_t i = 0; i < ks.size(); ++i) define(to, ks[i], get_el(from, ks[i]));
    return to;
});
DEFUN("eemacs--js-own-p", (Value o, Value k) -> Value {
    static const Value slow = intern("wjs-own-p/lisp");
    const Value key = key_of(k);
    const int r = nilp(key) ? -1 : own_p(o, key);
    return r < 0 ? lisp(slow, o, k) : boolv(r != 0);
});
DEFUN("eemacs--js-string", (Value v) -> Value {
    static const Value slow = intern("wjs-string/lisp");
    const Value s = text_of(v);
    return nilp(s) ? lisp(slow, v) : s;
});
DEFUN("eemacs--js-integer", (Value v, Opt<Value> dflt) -> Value {
    static const Value slow = intern("wjs-integer/lisp");
    if (fixnump(v)) return v;
    if (nilp(v) && dflt && !nilp(*dflt)) return *dflt;
    std::int64_t i = 0;
    return integer(v, false, 0, i) ? make_fixnum(i) : lisp(slow, v, dflt ? *dflt : Qnil);
});
DEFUN("eemacs--js-array-list", (Value a) -> Value {
    static const Value slow = intern("wjs-array-list/lisp");
    Value* p = nullptr;
    std::int64_t n = 0;
    if (nothing(a)) return Qnil;
    if (!array_p(a) || !nilp(items(a)[5]) || !elements(a, p, n)) return lisp(slow, a);
    Value l = Qnil;
    for (std::int64_t i = n; i-- > 0;) l = cons(items(items(a)[4])[i], l);
    return l;
});
DEFUN("eemacs--js-spread", (Value a) -> Value {
    static const Value slow = intern("wjs-spread/lisp");
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!array_p(a) || !nilp(items(a)[5]) || !elements(a, p, n)) return lisp(slow, a);
    Value l = Qnil;
    for (std::int64_t i = n; i-- > 0;) l = cons(items(items(a)[4])[i], l);
    return l;
});
DEFUN("eemacs--js-push", (Value a, Value v) -> Value {
    static const Value slow = intern("wjs-push/lisp");
    if (!array_p(a) || !vectorp(items(a)[4]) || !fixnump(items(a)[7])) return lisp(slow, a, v);
    const std::int64_t n = xfixnum(items(a)[7]);
    if (!grow(a, n + 1)) return lisp(slow, a, v);
    return items(items(a)[4])[n] = v;
});
DEFUN("eemacs--js-arguments", (Value l) -> Value {
    GcVec v;
    for (Value x = l; consp(x); x = XCDR(x)) v.push_back(XCAR(x));
    const Value a = make_array(v.data(), static_cast<std::int64_t>(v.size()));
    items(a)[3] = N().Arguments;
    return a;
});
// (the iterator of `for of' and of destructuring: [wjs-iter KIND WHAT INDEX VALUE])
DEFUN("eemacs--js-iter", (Value v) -> Value {
    static const Value slow = intern("wjs-iter/lisp"), tag = intern("wjs-iter"), array = intern("array"), string = intern("string");
    const bool plain = array_p(v) && nilp(items(v)[5]) && own(v, N().iterator, none()) == none();
    if (!plain && !stringp(v)) return lisp(slow, v);
    const Value it = make_pvec(PVec::Record, 5, Qnil);
    items(it)[0] = tag;
    items(it)[1] = plain ? array : string;
    items(it)[2] = v;
    items(it)[3] = make_fixnum(0);
    return it;
});
#define EEMACS_JS_NEXT(NAME, SLOW, DONE)                                                                                                    \
    DEFUN(NAME, (Value it) -> Value {                                                                                                         \
        static const Value slow = intern(SLOW), tag = intern("wjs-iter"), array = intern("array"), string = intern("string");                 \
        if (!recordp(it) || size_of(it) != 5 || items(it)[0] != tag || !fixnump(items(it)[3])) return lisp(slow, it);                         \
        const Value s = items(it)[2];                                                                                                         \
        const std::int64_t i = xfixnum(items(it)[3]);                                                                                         \
        if (items(it)[1] == array) {                                                                                                          \
            Value x = Qnil;                                                                                                                   \
            if (!array_p(s) || !vectorp(items(s)[4]) || !fixnump(items(s)[7])) return lisp(slow, it);                                         \
            if (!element(s, i, x)) { DONE }                                                                                                   \
            items(it)[3] = make_fixnum(i + 1);                                                                                                \
            return x;                                                                                                                         \
        }                                                                                                                                     \
        if (items(it)[1] == string && stringp(s)) {                                                                                           \
            if (i >= xstring(s)->size) { DONE }                                                                                               \
            items(it)[3] = make_fixnum(i + 1);                                                                                                \
            return part(s, i, i + 1);                                                                                                         \
        }                                                                                                                                     \
        return lisp(slow, it);                                                                                                                \
    });
EEMACS_JS_NEXT("eemacs--js-iter-next", "wjs-iter-next/lisp", return N().done;)
EEMACS_JS_NEXT("eemacs--js-iter-step", "wjs-iter-step/lisp", items(it)[1] = intern("over"); return Qnil;)
#undef EEMACS_JS_NEXT
DEFUN("eemacs--js-lazy-closure", (Value later, Rest r) -> Value {
    static const Value slow = intern("wjs-lazy-closure/lisp"), make = xsymbol(intern("make-closure"))->function;
    std::array<Value, 33> a{};
    if (r.n > 32 || !vectorp(later) || size_of(later) < 2) {
        GcVec v;
        v.push_back(later);
        for (const Value x : r) v.push_back(x);
        return funcall(slow, v.data(), static_cast<std::int64_t>(v.size()));
    }
    bool ready = items(later)[1] == Qt && subrp(make);
    if (!ready && subrp(make) && size_of(later) >= 3) {
        // made again and again and never called (a handler made anew whenever its page is drawn): compiled, it is cheaper to make
        static const Value compile = intern("eemacs--js-compile-later");
        const std::int64_t made = fixnump(items(later)[2]) ? xfixnum(items(later)[2]) : 0;
        items(later)[2] = make_fixnum(made + 1);
        if (made >= 4) {
            const Value how = items(later)[0];
            const Value proto = consp(how) ? lisp(compile, how) : funcall(how, nullptr, 0);
            items(later)[0] = proto;
            items(later)[1] = Qt;
            ready = true;
        }
    }
    a[0] = ready ? items(later)[0] : later;
    for (std::int64_t i = 0; i < r.n; ++i) a[static_cast<std::size_t>(i) + 1] = r[i];
    return ready ? xsubr(make)->fn(a.data(), r.n + 1) : funcall(slow, a.data(), r.n + 1);
});

} // EL_INIT

// ── Array ───────────────────────────────────────────────────────────────

namespace js {
namespace {

/// Is `a` before `b` for `sort' without a function: as text, what is undefined last.
struct Keyed {
    std::string key;
    bool last;
    std::size_t at;
};

} // namespace
} // namespace js

EL_INIT(js_lib_array) {

EEMACS_JS_METHOD("Array.isArray", return bool_of(array_p(arg(r, 0)) && items(arg(r, 0))[3] == N().Array);)
EEMACS_JS_METHOD("Array.prototype.push",
    if (!plain_array_p(self) || !vectorp(items(self)[4]) || !fixnump(items(self)[7])) return lispy();
    std::int64_t n = xfixnum(items(self)[7]);
    if (n + r.n > 50000000 || !grow(self, n + r.n)) return lispy();
    for (std::int64_t i = 0; i < r.n; ++i) items(items(self)[4])[n++] = r[i];
    return make_fixnum(n);)
EEMACS_JS_METHOD("Array.prototype.pop",
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!elements(self, p, n)) return lispy();
    if (n == 0) return Qnil;
    const Value v = p[n - 1];
    p[n - 1] = Qnil;
    items(self)[7] = make_fixnum(n - 1);
    return v;)
EEMACS_JS_METHOD("Array.prototype.shift",
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!plain_array_p(self) || !elements(self, p, n)) return lispy();
    if (n == 0) return Qnil;
    const Value v = p[0];
    std::copy(p + 1, p + n, p);
    p[n - 1] = Qnil;
    items(self)[7] = make_fixnum(n - 1);
    return v;)
EEMACS_JS_METHOD("Array.prototype.unshift",
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!plain_array_p(self) || !elements(self, p, n) || n + r.n > 50000000 || !grow(self, n + r.n)) return lispy();
    p = items(items(self)[4]);
    std::copy_backward(p, p + n, p + n + r.n);
    for (std::int64_t i = 0; i < r.n; ++i) p[i] = r[i];
    return make_fixnum(n + r.n);)
EEMACS_JS_METHOD("Array.prototype.splice",
    Value* p = nullptr;
    std::int64_t n = 0, i = 0, c = 0;
    if (!plain_array_p(self) || !elements(self, p, n) || !at(arg(r, 0), n, 0, i)) return lispy();
    if (nilp(arg(r, 1))) c = nilp(arg(r, 0)) ? 0 : n - i;
    else if (integer(arg(r, 1), false, 0, c)) c = std::max<std::int64_t>(0, std::min(c, n - i));
    else return lispy();
    const std::int64_t add = std::max<std::int64_t>(0, r.n - 2);
    if (n - c + add > 50000000) return lispy();
    const Value gone = make_array(p + i, c);
    const Value data = make_vector(n - c + add, Qnil);
    Value* q = items(data);
    p = items(items(self)[4]);
    std::copy(p, p + i, q);
    for (std::int64_t k = 0; k < add; ++k) q[i + k] = r[k + 2];
    std::copy(p + i + c, p + n, q + i + add);
    items(self)[4] = data;
    items(self)[7] = make_fixnum(n - c + add);
    return species(self, gone);)
EEMACS_JS_METHOD("Array.prototype.reverse",
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!plain_array_p(self) || !elements(self, p, n)) return lispy();
    std::reverse(p, p + n);
    return self;)
EEMACS_JS_METHOD("Array.prototype.slice",
    Value* p = nullptr;
    std::int64_t n = 0, i = 0, j = 0;
    if (!elements(self, p, n) || !at(arg(r, 0), n, 0, i) || !at(arg(r, 1), n, n, j)) return lispy();
    return species(self, make_array(p + i, std::max<std::int64_t>(0, j - i)));)
EEMACS_JS_METHOD("Array.prototype.concat",
    // (what each is taken for is found first, quietly: Lisp does it all when a script would have to be asked)
    std::array<char, 17> spread{};
    if (r.n > 15) return lispy();
    std::int64_t total = 0;
    for (std::int64_t i = 0; i <= r.n; ++i) {
        const Value x = i == 0 ? self : r[i - 1];
        Value v = Qnil;
        Value* p = nullptr;
        std::int64_t n = 0;
        if (!recordp(x)) {
            ++total;
            continue;
        }
        if (array_p(x) && nilp(items(x)[2])) {
            if (!nilp(items(x)[5]) || !elements(x, p, n)) return lispy();
            spread[static_cast<std::size_t>(i)] = 1;
            total += n;
            continue;
        }
        if (array_p(x) || !quiet(x, N().spreadable, v) || !nilp(v)) return lispy();
        ++total;
    }
    if (total > 50000000) return lispy();
    const Value data = make_vector(total, Qnil);
    Value* q = items(data);
    for (std::int64_t i = 0; i <= r.n; ++i) {
        const Value x = i == 0 ? self : r[i - 1];
        if (spread[static_cast<std::size_t>(i)] == 0) *q++ = x;
        else q = std::copy(items(items(x)[4]), items(items(x)[4]) + xfixnum(items(x)[7]), q);
    }
    return species(self, array_of(data, total));)
EEMACS_JS_METHOD("Array.prototype.indexOf",
    Value* p = nullptr;
    std::int64_t n = 0, i = 0;
    if (!elements(self, p, n) || !at(arg(r, 1), n, 0, i)) return lispy();
    const Value v = arg(r, 0);
    for (; i < n; ++i)
        if (same(p[i], v)) return make_fixnum(i);
    return make_fixnum(-1);)
EEMACS_JS_METHOD("Array.prototype.lastIndexOf",
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!elements(self, p, n)) return lispy();
    const Value v = arg(r, 0);
    for (std::int64_t i = n; i-- > 0;)
        if (same(p[i], v)) return make_fixnum(i);
    return make_fixnum(-1);)
EEMACS_JS_METHOD("Array.prototype.includes",
    Value* p = nullptr;
    std::int64_t n = 0, i = 0;
    if (!elements(self, p, n) || !at(arg(r, 1), n, 0, i)) return lispy();
    const Value v = arg(r, 0);
    for (; i < n; ++i)
        if (same_zero(p[i], v)) return Qt;
    return N().false_;)
EEMACS_JS_METHOD("Array.prototype.join",
    Value* p = nullptr;
    std::int64_t n = 0;
    const Value sep = arg(r, 0);
    if (!array_p(self) || !nilp(items(self)[5]) || !elements(self, p, n) || !(nilp(sep) || stringp(sep))) return lispy();
    Text out;
    for (std::int64_t i = 0; i < n; ++i) {
        if (i > 0) {
            if (nilp(sep)) out.add(",");
            else out.add(sep);
        }
        if (nothing(p[i])) continue;
        const Value s = text_of(p[i]);
        if (nilp(s)) return lispy();   // (an object: it says what it is as text)
        out.add(s);
    }
    return out.mixed() ? lispy() : out.make();)
EEMACS_JS_METHOD("Array.prototype.forEach",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    if (!array_p(self) || !function_p(g)) return lispy();
    for (std::int64_t i = 0; element(self, i, x); ++i) (void)call(g, that, x, make_fixnum(i), self);
    return Qnil;)
EEMACS_JS_METHOD("Array.prototype.map",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!elements(self, p, n) || !function_p(g)) return lispy();
    const Value out = make_vector(n, Qnil);
    for (std::int64_t i = 0; element(self, i, x); ++i) {
        const Value v = call(g, that, x, make_fixnum(i), self);
        if (i < n) items(out)[i] = v;
    }
    return species(self, array_of(out, n));)
EEMACS_JS_METHOD("Array.prototype.filter",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    if (!array_p(self) || !function_p(g)) return lispy();
    GcVec out;
    for (std::int64_t i = 0; element(self, i, x); ++i) {
        const Value kept = x;
        if (truth(call(g, that, x, make_fixnum(i), self))) out.push_back(kept);
    }
    return species(self, make_array(out.data(), static_cast<std::int64_t>(out.size())));)
EEMACS_JS_METHOD("Array.prototype.some",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    if (!array_p(self) || !function_p(g)) return lispy();
    for (std::int64_t i = 0; element(self, i, x); ++i)
        if (truth(call(g, that, x, make_fixnum(i), self))) return Qt;
    return N().false_;)
EEMACS_JS_METHOD("Array.prototype.every",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    if (!array_p(self) || !function_p(g)) return lispy();
    for (std::int64_t i = 0; element(self, i, x); ++i)
        if (!truth(call(g, that, x, make_fixnum(i), self))) return N().false_;
    return Qt;)
EEMACS_JS_METHOD("Array.prototype.find",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    if (!array_p(self) || !function_p(g)) return lispy();
    for (std::int64_t i = 0; element(self, i, x); ++i) {
        const Value v = x;
        if (truth(call(g, that, v, make_fixnum(i), self))) return v;
    }
    return Qnil;)
EEMACS_JS_METHOD("Array.prototype.findIndex",
    const Value g = arg(r, 0), that = arg(r, 1);
    Value x = Qnil;
    if (!array_p(self) || !function_p(g)) return lispy();
    for (std::int64_t i = 0; element(self, i, x); ++i)
        if (truth(call(g, that, x, make_fixnum(i), self))) return make_fixnum(i);
    return make_fixnum(-1);)
EEMACS_JS_METHOD("Array.prototype.reduce",
    const Value g = arg(r, 0);
    Value x = Qnil, acc = arg(r, 1);
    std::int64_t i = 0;
    if (!array_p(self) || !function_p(g)) return lispy();
    if (r.n < 2) {
        if (!element(self, 0, acc)) return lispy();   // (nothing to begin with: an error)
        i = 1;
    }
    for (; element(self, i, x); ++i) acc = call(g, Qnil, acc, x, make_fixnum(i), self);
    return acc;)
EEMACS_JS_METHOD("Array.prototype.sort",
    const Value cmp = arg(r, 0);
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!plain_array_p(self) || !elements(self, p, n)) return lispy();
    GcVec keep, v;
    keep.assign(p, p + n);
    if (function_p(cmp)) {
        static const Value number = intern("wjs-to-number");
        v.assign(p, p + n);
        std::stable_sort(v.begin(), v.end(), [&](Value a, Value b) {
            if (nilp(a)) return false;
            if (nilp(b)) return true;
            const Value c = call(cmp, Qnil, a, b);
            if (fixnump(c)) return xfixnum(c) < 0;
            const Value d = floatp(c) ? c : lisp(number, c);
            return fixnump(d) ? xfixnum(d) < 0 : floatp(d) && xfloat(d) < 0;
        });
    } else {
        std::vector<Keyed> keys;
        keys.reserve(static_cast<std::size_t>(n));
        bool wide = false, raw = false;
        for (std::int64_t i = 0; i < n; ++i) {
            const Value s = nilp(keep[static_cast<std::size_t>(i)]) ? empty() : text_of(keep[static_cast<std::size_t>(i)]);
            if (nilp(s)) return lispy();
            wide = wide || xstring(s)->multibyte();
            raw = raw || (!xstring(s)->multibyte() && !ascii(xstring(s)->sv()));
            keys.push_back({std::string(xstring(s)->sv()), nilp(keep[static_cast<std::size_t>(i)]), static_cast<std::size_t>(i)});
        }
        if (wide && raw) return lispy();
        std::stable_sort(keys.begin(), keys.end(), [](const Keyed& a, const Keyed& b) { return a.last != b.last ? b.last : !a.last && a.key < b.key; });
        for (const Keyed& k : keys) v.push_back(keep[k.at]);
    }
    const Value data = make_vector(n, Qnil);
    std::copy(v.begin(), v.end(), items(data));
    items(self)[4] = data;
    items(self)[7] = make_fixnum(n);
    return self;)

} // EL_INIT

// ── Object, Function ─────────────────────────────────────────────────────

EL_INIT(js_lib_object) {

EEMACS_JS_METHOD("Object.keys",
    const Value o = arg(r, 0);
    GcVec ks;
    if (!object_p(o) || !own_keys(o, false, false, ks)) return lispy();
    for (std::size_t i = 0; i < ks.size(); ++i) ks[i] = key_value(ks[i]);
    return make_array(ks.data(), static_cast<std::int64_t>(ks.size()));)
EEMACS_JS_METHOD("Object.values",
    const Value o = arg(r, 0);
    GcVec ks;
    if (!object_p(o) || !own_keys(o, false, false, ks)) return lispy();
    for (std::size_t i = 0; i < ks.size(); ++i) ks[i] = get_el(o, ks[i]);
    return make_array(ks.data(), static_cast<std::int64_t>(ks.size()));)
EEMACS_JS_METHOD("Object.entries",
    const Value o = arg(r, 0);
    GcVec ks;
    if (!object_p(o) || !own_keys(o, false, false, ks)) return lispy();
    for (std::size_t i = 0; i < ks.size(); ++i) {
        Value pair[] = {key_value(ks[i]), Qnil};
        pair[1] = get_el(o, ks[i]);
        ks[i] = make_array(pair, 2);
    }
    return make_array(ks.data(), static_cast<std::int64_t>(ks.size()));)
EEMACS_JS_METHOD("Object.assign",
    const Value o = arg(r, 0);
    for (std::int64_t i = 1; i < r.n; ++i) {
        const Value x = r[i];
        if (nothing(x) || x == Qt || x == N().false_ || numberp(x)) continue;
        GcVec ks;
        if (!own_keys(x, false, false, ks) || !own_keys(x, false, true, ks)) {   // (the rest is Lisp's)
            r.p[i - 1] = o;
            return call_slow(slow, self, Rest{r.p + i - 1, r.n - i + 1});
        }
        bool unsure = false;
        for (std::size_t j = 0; j < ks.size(); ++j) {
            const Value k = ks[j];
            if (unsure) {   // (a getter may have taken away what comes after it)
                GcVec now;
                keys_of(x, false, false, now);
                keys_of(x, false, true, now);
                if (std::find(now.begin(), now.end(), k) == now.end()) continue;
            } else if (recordp(x) && slot_p(own(x, k, none()))) unsure = true;
            (void)put_el(o, k, get_el(x, k));
        }
    }
    return o;)
EEMACS_JS_METHOD("Object.getPrototypeOf",
    const Value o = arg(r, 0);
    if (!recordp(o) || items(o)[0] != N().js) return lispy();
    return nilp(items(o)[1]) ? N().null : items(o)[1];)
EEMACS_JS_METHOD("Object.prototype.hasOwnProperty",
    const Value key = key_of(arg(r, 0));
    const int had = nilp(key) ? -1 : own_p(self, key);
    return had < 0 ? lispy() : bool_of(had != 0);)
EEMACS_JS_METHOD("Function.prototype.call",
    Value no[] = {Qnil};
    if (!function_p(self)) return lispy();
    return r.n == 0 ? funcall(self, no, 1) : funcall(self, r.p, r.n);)
EEMACS_JS_METHOD("Function.prototype.apply",
    const Value that = arg(r, 0), args = arg(r, 1);
    Value* p = nullptr;
    std::int64_t n = 0;
    if (!function_p(self) || !(nothing(args) || (array_p(args) && nilp(items(args)[5]) && elements(args, p, n)))) return lispy();
    if (n < 16) {
        std::array<Value, 17> a{};
        a[0] = that;
        std::copy(p, p + n, a.begin() + 1);
        return funcall(self, a.data(), n + 1);
    }
    GcVec v;
    v.push_back(that);
    v.insert(v.end(), p, p + n);
    return funcall(self, v.data(), n + 1);)

} // EL_INIT

// ── String ──────────────────────────────────────────────────────────────

namespace js {
namespace {

[[nodiscard]] bool blank(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
/// The character `s`'s byte `at` begins, or -1 where Lisp has to say.
[[nodiscard]] std::int64_t char_at(std::string_view b, std::size_t at) {
    const auto u = [&](std::size_t i) { return static_cast<std::uint32_t>(static_cast<unsigned char>(b[i])); };
    const std::uint32_t c = u(at);
    if (c < 0x80) return c;
    if (c >= 0xC2 && c < 0xE0 && at + 1 < b.size()) return ((c & 0x1F) << 6) | (u(at + 1) & 0x3F);
    if (c >= 0xE0 && c < 0xF0 && at + 2 < b.size()) return ((c & 0x0F) << 12) | ((u(at + 1) & 0x3F) << 6) | (u(at + 2) & 0x3F);
    if (c >= 0xF0 && c < 0xF5 && at + 3 < b.size()) return ((c & 0x07) << 18) | ((u(at + 1) & 0x3F) << 12) | ((u(at + 2) & 0x3F) << 6) | (u(at + 3) & 0x3F);
    return -1;
}
/// `s` with `from` (not empty) made `to` once or wherever it is.
[[nodiscard]] bool replaced(Value s, Value from, Value to, bool all, Text& out) {
    const auto *x = el::xstring(s), *f = el::xstring(from);
    const std::string_view h = x->sv(), needle = f->sv();
    std::size_t at = 0;
    out.multibyte = x->multibyte();
    out.raw = !x->multibyte() && !ascii(h);
    for (bool go = true; go;) {
        const std::size_t hit = h.find(needle, at);
        if (hit == std::string_view::npos) break;
        out.add(h.substr(at, hit - at));
        out.add(to);
        at = hit + needle.size();
        go = all;
    }
    out.add(h.substr(at));
    return !out.mixed();
}

} // namespace
} // namespace js

EL_INIT(js_lib_string) {

EEMACS_JS_METHOD("String.prototype.charAt",
    std::int64_t i = 0;
    if (!stringp(self) || !integer(arg(r, 0), true, 0, i)) return lispy();
    return i >= 0 && i < xstring(self)->size ? part(self, i, i + 1) : empty();)
EEMACS_JS_METHOD("String.prototype.charCodeAt",
    std::int64_t i = 0;
    if (!stringp(self) || !integer(arg(r, 0), true, 0, i)) return lispy();
    const auto* s = xstring(self);
    if (i < 0 || i >= s->size) return make_float(std::numeric_limits<double>::quiet_NaN());
    const std::int64_t c = narrow(s) ? static_cast<unsigned char>(s->data[i]) : char_at(s->sv(), byte_at(self, i));
    return c < 0 ? lispy() : make_fixnum(c);)
EEMACS_JS_METHOD("String.prototype.indexOf",
    const Value x = arg(r, 0);
    std::int64_t i = 0;
    if (!stringp(self) || !stringp(x) || !integer(arg(r, 1), true, 0, i) || !searchable(xstring(self), xstring(x))) return lispy();
    return make_fixnum(search(self, xstring(x), std::max<std::int64_t>(0, std::min(xstring(self)->size, i))));)
EEMACS_JS_METHOD("String.prototype.includes",
    const Value x = arg(r, 0);
    std::int64_t i = 0;
    if (!stringp(self) || !stringp(x) || !integer(arg(r, 1), true, 0, i) || !searchable(xstring(self), xstring(x))) return lispy();
    return bool_of(search(self, xstring(x), std::max<std::int64_t>(0, std::min(xstring(self)->size, i))) >= 0);)
EEMACS_JS_METHOD("String.prototype.startsWith",
    const Value x = arg(r, 0);
    std::int64_t i = 0;
    if (!stringp(self) || !stringp(x) || !integer(arg(r, 1), true, 0, i) || !searchable(xstring(self), xstring(x))) return lispy();
    const auto *s = xstring(self), *p = xstring(x);
    i = std::max<std::int64_t>(0, std::min(s->size, i));
    return bool_of(i + p->size <= s->size && s->sv().substr(byte_at(self, i), p->sv().size()) == p->sv());)
EEMACS_JS_METHOD("String.prototype.endsWith",
    const Value x = arg(r, 0);
    if (!stringp(self) || !stringp(x) || !nilp(arg(r, 1)) || !searchable(xstring(self), xstring(x))) return lispy();
    const std::string_view s = xstring(self)->sv(), p = xstring(x)->sv();
    return bool_of(p.size() <= s.size() && s.substr(s.size() - p.size()) == p);)
EEMACS_JS_METHOD("String.prototype.slice",
    std::int64_t i = 0, j = 0;
    if (!stringp(self)) return lispy();
    const std::int64_t n = xstring(self)->size;
    if (!at(arg(r, 0), n, 0, i) || !at(arg(r, 1), n, n, j)) return lispy();
    return i < j ? part(self, i, j) : empty();)
EEMACS_JS_METHOD("String.prototype.substring",
    std::int64_t i = 0, j = 0;
    if (!stringp(self)) return lispy();
    const std::int64_t n = xstring(self)->size;
    if (!integer(arg(r, 0), true, 0, i) || !integer(arg(r, 1), true, n, j)) return lispy();
    i = std::max<std::int64_t>(0, std::min(n, i));
    j = std::max<std::int64_t>(0, std::min(n, j));
    return i == j ? empty() : part(self, std::min(i, j), std::max(i, j));)
EEMACS_JS_METHOD("String.prototype.substr",
    std::int64_t i = 0, c = 0;
    if (!stringp(self)) return lispy();
    const std::int64_t n = xstring(self)->size;
    if (!at(arg(r, 0), n, 0, i) || !integer(arg(r, 1), true, n, c)) return lispy();
    const std::int64_t j = std::min(n, i + std::max<std::int64_t>(0, std::min(n, c)));
    return i < j ? part(self, i, j) : empty();)
#define EEMACS_JS_CASE(NAME, FROM, TO, BY)                                                                                                  \
    EEMACS_JS_METHOD(NAME,                                                                                                                   \
        if (!stringp(self) || !ascii(xstring(self)->sv())) return lispy();                                                                   \
        const std::string_view s = xstring(self)->sv();                                                                                      \
        std::size_t i = 0;                                                                                                                   \
        while (i < s.size() && !(s[i] >= FROM && s[i] <= TO)) ++i;                                                                           \
        if (i == s.size()) return self;                                                                                                      \
        std::string out(s);                                                                                                                  \
        for (; i < out.size(); ++i)                                                                                                          \
            if (out[i] >= FROM && out[i] <= TO) out[i] = static_cast<char>(out[i] + (BY));                                                   \
        return make_string(out, xstring(self)->multibyte());)
EEMACS_JS_CASE("String.prototype.toLowerCase", 'A', 'Z', 32)
EEMACS_JS_CASE("String.prototype.toUpperCase", 'a', 'z', -32)
#undef EEMACS_JS_CASE
#define EEMACS_JS_TRIM(NAME, START, END)                                                                                                    \
    EEMACS_JS_METHOD(NAME,                                                                                                                   \
        if (!stringp(self)) return lispy();                                                                                                  \
        const std::string_view s = xstring(self)->sv();                                                                                      \
        std::size_t a = 0, b = s.size();                                                                                                     \
        if (START) {                                                                                                                         \
            while (a < b && blank(s[a])) ++a;                                                                                                \
            if (a < b && static_cast<unsigned char>(s[a]) >= 0x80) return lispy();                                                           \
        }                                                                                                                                    \
        if (END) {                                                                                                                           \
            while (b > a && blank(s[b - 1])) --b;                                                                                            \
            if (b > a && static_cast<unsigned char>(s[b - 1]) >= 0x80) return lispy();                                                       \
        }                                                                                                                                    \
        return a == 0 && b == s.size() ? self : make_string(s.substr(a, b - a), xstring(self)->multibyte());)
EEMACS_JS_TRIM("String.prototype.trim", true, true)
EEMACS_JS_TRIM("String.prototype.trimStart", true, false)
EEMACS_JS_TRIM("String.prototype.trimEnd", false, true)
#undef EEMACS_JS_TRIM
EEMACS_JS_METHOD("String.prototype.split",
    const Value sep = arg(r, 0);
    if (!stringp(self) || !stringp(sep) || xstring(sep)->size == 0 || !nilp(arg(r, 1)) || !searchable(xstring(self), xstring(sep))) return lispy();
    const std::string_view s = xstring(self)->sv(), by = xstring(sep)->sv();
    const bool wide = xstring(self)->multibyte();
    GcVec out;
    for (std::size_t at = 0;;) {
        const std::size_t hit = s.find(by, at);
        out.push_back(make_string(s.substr(at, hit == std::string_view::npos ? std::string_view::npos : hit - at), wide));
        if (hit == std::string_view::npos) break;
        at = hit + by.size();
    }
    return make_array(out.data(), static_cast<std::int64_t>(out.size()));)
EEMACS_JS_METHOD("String.prototype.concat",
    if (!stringp(self)) return lispy();
    Text out;
    out.add(self);
    for (const Value x : r) {
        const Value s = text_of(x);
        if (nilp(s)) return lispy();
        out.add(s);
    }
    return out.mixed() ? lispy() : out.make();)
#define EEMACS_JS_REPLACE(NAME, ALL)                                                                                                        \
    EEMACS_JS_METHOD(NAME,                                                                                                                   \
        const Value from = arg(r, 0), to = arg(r, 1);                                                                                        \
        if (!stringp(self) || !stringp(from) || !stringp(to) || xstring(from)->size == 0 || !searchable(xstring(self), xstring(from)) ||     \
            xstring(to)->sv().find('$') != std::string_view::npos)                                                                           \
            return lispy();                                                                                                                  \
        Text out;                                                                                                                            \
        return replaced(self, from, to, ALL, out) ? out.make() : lispy();)
EEMACS_JS_REPLACE("String.prototype.replace", false)
EEMACS_JS_REPLACE("String.prototype.replaceAll", true)
#undef EEMACS_JS_REPLACE

} // EL_INIT

// ── Map, Set ────────────────────────────────────────────────────────────

namespace js {
namespace {

/// What a Map or a Set (`cls`) keeps: [TABLE FIRST LAST], or nil for what is none.
[[nodiscard]] Value kept(Value self, Value cls) {
    if (!el::recordp(self) || size_of(self) < 7 || items(self)[0] != N().js || items(self)[3] != cls) return Qnil;
    const Value d = items(self)[4];
    return el::vectorp(d) && size_of(d) == 3 && el::hashtablep(items(d)[0]) ? d : Qnil;
}
/// wjs-map-put: a node [KEY VALUE NEXT PREVIOUS GONE] at the end of the line.
void map_put(Value d, Value k, Value v) {
    Value n = el::hash_table_get(items(d)[0], k, Qnil);
    if (!el::nilp(n)) {
        items(n)[1] = v;
        return;
    }
    n = el::make_vector(5, Qnil);
    items(n)[0] = el::floatp(k) && el::xfloat(k) == 0 ? el::make_fixnum(0) : k;
    items(n)[1] = v;
    items(n)[3] = items(d)[2];
    el::hash_table_put(items(d)[0], k, n);
    if (el::nilp(items(d)[2])) items(d)[1] = n;
    else items(items(d)[2])[2] = n;
    items(d)[2] = n;
}
[[nodiscard]] std::uint64_t mix(std::uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    return x;
}

} // namespace
} // namespace js

EL_INIT(js_lib_map) {

// (the test of a Map's table: what is the same key, -0 being 0 and NaN itself)
DEFUN("eemacs--js-zero-equal", (Value a, Value b) -> Value {
    static const Value equal = intern("="), text = intern("string=");
    if (a == b) return Qt;
    if (plain_number(a) && plain_number(b)) return boolv(fixnump(a) && fixnump(b) ? false : real(a) == real(b) || (std::isnan(real(a)) && std::isnan(real(b))));
    if (stringp(a) && stringp(b)) {
        const auto *x = xstring(a), *y = xstring(b);
        if (x->size != y->size) return Qnil;
        if (x->sv() == y->sv()) return Qt;
        return x->multibyte() == y->multibyte() ? Qnil : lisp(text, a, b);
    }
    if (consp(a) && consp(b)) return fixnump(XCDR(a)) && fixnump(XCDR(b)) ? boolv(XCDR(a) == XCDR(b)) : lisp(equal, XCDR(a), XCDR(b));
    return Qnil;
});
DEFUN("eemacs--js-zero-hash", (Value k) -> Value {
    static const Value big = intern("sxhash-eql");
    std::uint64_t h = 0;
    if (fixnump(k)) h = mix(static_cast<std::uint64_t>(xfixnum(k)));
    else if (floatp(k)) {
        const double d = xfloat(k);
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, sizeof bits);
        h = std::isnan(d) ? 7 : d == std::trunc(d) && std::fabs(d) < 9.0e18 ? mix(static_cast<std::uint64_t>(static_cast<std::int64_t>(d))) : mix(bits);
    } else if (stringp(k)) h = std::hash<std::string_view>{}(xstring(k)->sv());
    else if (consp(k)) return fixnump(XCDR(k)) ? make_fixnum(static_cast<std::int64_t>(mix(static_cast<std::uint64_t>(xfixnum(XCDR(k)))) >> 4)) : lisp(big, XCDR(k));
    else h = mix(k.bits);
    return make_fixnum(static_cast<std::int64_t>(h >> 4));
});
EEMACS_JS_METHOD("Map.prototype.get",
    const Value d = kept(self, N().Map);
    if (nilp(d)) return lispy();
    const Value n = hash_table_get(items(d)[0], arg(r, 0), Qnil);
    return nilp(n) ? Qnil : items(n)[1];)
EEMACS_JS_METHOD("Map.prototype.has",
    const Value d = kept(self, N().Map);
    return nilp(d) ? lispy() : bool_of(!nilp(hash_table_get(items(d)[0], arg(r, 0), Qnil)));)
EEMACS_JS_METHOD("Map.prototype.set",
    const Value d = kept(self, N().Map);
    if (nilp(d)) return lispy();
    map_put(d, arg(r, 0), arg(r, 1));
    return self;)
EEMACS_JS_METHOD("Set.prototype.has",
    const Value d = kept(self, N().Set);
    return nilp(d) ? lispy() : bool_of(!nilp(hash_table_get(items(d)[0], arg(r, 0), Qnil)));)
EEMACS_JS_METHOD("Set.prototype.add",
    const Value d = kept(self, N().Set);
    if (nilp(d)) return lispy();
    const Value k = floatp(arg(r, 0)) && xfloat(arg(r, 0)) == 0 ? make_fixnum(0) : arg(r, 0);
    map_put(d, k, k);
    return self;)

} // EL_INIT

// ── JSON ────────────────────────────────────────────────────────────────

namespace js {
namespace {

/// JSON text read into a script's values. Anything but plain, right JSON
/// makes it give up (`bad`): Lisp reads that, and says what is wrong with it.
struct Reader {
    const char* p;
    const char* end;
    bool wide;   // the text is characters, not bytes
    Value object_proto;
    int depth = 0;
    bool bad = false;

    void space() {
        while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p;
    }
    [[nodiscard]] Value fail() {
        bad = true;
        return Qnil;
    }
    [[nodiscard]] bool word(std::string_view w) {
        if (static_cast<std::size_t>(end - p) < w.size() || std::string_view(p, w.size()) != w) return false;
        p += w.size();
        return true;
    }
    [[nodiscard]] static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
    [[nodiscard]] int unit() {   // \uXXXX, after the u
        if (end - p < 4) return -1;
        int v = 0;
        for (int i = 0; i < 4; ++i) {
            const int h = hex(p[i]);
            if (h < 0) return -1;
            v = v * 16 + h;
        }
        p += 4;
        return v;
    }
    static void put(std::string& out, std::uint32_t c) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    /// A string, after its opening quote: its bytes in `out`, whether any is past ASCII in `high`.
    [[nodiscard]] bool text(std::string& out, bool& high) {
        out.clear();
        high = false;
        bool bytes = false;   // some of the text itself is past ASCII
        for (;;) {
            const char* from = p;
            while (p < end && *p != '"' && *p != '\\' && static_cast<unsigned char>(*p) >= 0x20) {
                bytes = bytes || static_cast<unsigned char>(*p) >= 0x80;
                ++p;
            }
            out.append(from, p);
            high = high || bytes;
            if (p >= end || static_cast<unsigned char>(*p) < 0x20) return false;
            if (*p++ == '"') return wide || !bytes;
            if (p >= end) return false;
            switch (*p++) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    int c = unit();
                    if (c < 0) return false;
                    if (c >= 0xD800 && c < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {   // (half a character: the other half comes next)
                        const char* const back = p;
                        p += 2;
                        const int low = unit();
                        if (low >= 0xDC00 && low < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                        else p = back;   // (or it does not, and half it stays)
                    }
                    high = high || c >= 0x80;
                    put(out, static_cast<std::uint32_t>(c));
                    break;
                }
                default: return false;
            }
        }
    }
    [[nodiscard]] Value number() {
        const char* from = p;
        if (p < end && *p == '-') ++p;
        if (p >= end || *p < '0' || *p > '9') return fail();
        if (*p == '0' && p + 1 < end && p[1] >= '0' && p[1] <= '9') return fail();
        while (p < end && *p >= '0' && *p <= '9') ++p;
        bool whole = true;
        if (p < end && *p == '.') {
            whole = false;
            ++p;
            if (p >= end || *p < '0' || *p > '9') return fail();
            while (p < end && *p >= '0' && *p <= '9') ++p;
        }
        if (p < end && (*p == 'e' || *p == 'E')) {
            whole = false;
            ++p;
            if (p < end && (*p == '+' || *p == '-')) ++p;
            if (p >= end || *p < '0' || *p > '9') return fail();
            while (p < end && *p >= '0' && *p <= '9') ++p;
        }
        if (whole && p - from <= 18) {
            std::int64_t v = 0;
            std::from_chars(from, p, v);
            return v >= -kWhole && v <= kWhole ? el::make_fixnum(v) : el::make_float(static_cast<double>(v));
        }
        double d = 0;
        if (std::from_chars(from, p, d).ec != std::errc() || !std::isfinite(d)) return fail();
        return el::make_float(d);
    }
    [[nodiscard]] Value value() {
        static const Value key = el::intern("wjs-key");
        space();
        if (p >= end || ++depth > 400) return fail();
        Value v = Qnil;
        std::string s;
        bool high = false;
        switch (*p) {
            case '{': {
                ++p;
                v = make_object(object_proto, Qnil);
                space();
                if (p < end && *p == '}') {
                    ++p;
                    break;
                }
                for (;;) {
                    space();
                    if (p >= end || *p++ != '"' || !text(s, high)) return fail();
                    const bool odd = s.empty() || high || s[0] == ':' || s == "nil" || s == "t" || s.find('\0') != std::string::npos;
                    const Value k = odd ? lisp(key, el::make_string(s, high)) : el::intern(s);
                    space();
                    if (p >= end || *p++ != ':') return fail();
                    const Value x = value();
                    if (bad) return Qnil;
                    put_raw(v, k, x);
                    space();
                    if (p < end && *p == ',') {
                        ++p;
                        continue;
                    }
                    if (p >= end || *p++ != '}') return fail();
                    break;
                }
                break;
            }
            case '[': {
                ++p;
                GcVec all;
                space();
                if (p < end && *p == ']') ++p;
                else
                    for (;;) {
                        all.push_back(value());
                        if (bad) return Qnil;
                        space();
                        if (p < end && *p == ',') {
                            ++p;
                            continue;
                        }
                        if (p >= end || *p++ != ']') return fail();
                        break;
                    }
                v = make_array(all.data(), static_cast<std::int64_t>(all.size()));
                break;
            }
            case '"':
                ++p;
                if (!text(s, high)) return fail();
                v = el::make_string(s, high);
                break;
            case 't':
                if (!word("true")) return fail();
                v = Qt;
                break;
            case 'f':
                if (!word("false")) return fail();
                v = N().false_;
                break;
            case 'n':
                if (!word("null")) return fail();
                v = N().null;
                break;
            default: v = number(); break;
        }
        --depth;
        return v;
    }
};

/// A script's value written as JSON (wjs-json-string, without a replacer).
struct Writer {
    Text out;
    std::string gap;   // what each level is set in by, or nothing
    std::vector<std::uint64_t> inside;

    void quote(Value s) {
        const auto* x = el::xstring(s);
        if (x->multibyte()) out.multibyte = true;
        else if (!out.raw && !ascii(x->sv())) out.raw = true;
        out.bytes.push_back('"');
        const std::string_view b = x->sv();
        for (std::size_t i = 0; i < b.size(); ++i) {
            const char c = b[i];
            const auto u = static_cast<unsigned char>(c);
            if (u == 0xED && x->multibyte() && i + 2 < b.size() && static_cast<unsigned char>(b[i + 1]) >= 0xA0) {   // (half a character, alone: by its number)
                std::array<char, 8> h{};
                std::snprintf(h.data(), h.size(), "\\u%04x", 0xD000 | ((static_cast<unsigned char>(b[i + 1]) & 0x3F) << 6) | (static_cast<unsigned char>(b[i + 2]) & 0x3F));
                out.bytes += h.data();
                i += 2;
                continue;
            }
            if (u >= 0x20 && c != '"' && c != '\\') {
                out.bytes.push_back(c);
                continue;
            }
            switch (c) {
                case '"': out.bytes += "\\\""; break;
                case '\\': out.bytes += "\\\\"; break;
                case '\n': out.bytes += "\\n"; break;
                case '\r': out.bytes += "\\r"; break;
                case '\t': out.bytes += "\\t"; break;
                case '\b': out.bytes += "\\b"; break;
                case '\f': out.bytes += "\\f"; break;
                default: {
                    std::array<char, 8> h{};
                    std::snprintf(h.data(), h.size(), "\\u%04x", u);
                    out.bytes += h.data();
                }
            }
        }
        out.bytes.push_back('"');
    }
    void line(const std::string& indent) {
        if (gap.empty()) return;
        out.bytes.push_back('\n');
        out.bytes += indent;
    }
    /// `v`, the `index`th or the one called `name` of what holds it; false when it is nothing JSON has.
    [[nodiscard]] bool write(Value name, std::int64_t index, Value v, const std::string& indent) {
        static const Value to_json = el::intern("toJSON"), fail = el::intern("wjs-throw-error"), number = el::intern("wjs-number-string"), list = el::intern("wjs-array-list");
        const Names& n = N();
        if (object_p(v)) {
            const Value f = get_name(v, to_json);
            if (function_p(f)) v = call(f, v, el::nilp(name) ? decimal(index) : name);
        }
        if (el::recordp(v) && items(v)[0] == n.js && (items(v)[3] == n.Number || items(v)[3] == n.String || items(v)[3] == n.Boolean)) v = items(v)[4];
        if (el::nilp(v)) return false;
        if (el::stringp(v)) quote(v);
        else if (el::fixnump(v) || el::floatp(v)) {
            if (el::floatp(v) && !std::isfinite(el::xfloat(v))) out.add("null");
            else out.add(text_of(v));
        } else if (el::numberp(v)) out.add(lisp(number, v));
        else if (v == Qt) out.add("true");
        else if (v == n.false_) out.add("false");
        else if (v == n.null) out.add("null");
        else if (el::consp(v)) (void)lisp(fail, el::make_string("TypeError", false), el::make_string("Do not know how to serialize a BigInt", false));
        else if (el::symbolp(v) || function_p(v)) return false;
        else if (!el::recordp(v)) return false;
        else {
            if (std::find(inside.begin(), inside.end(), v.bits) != inside.end()) (void)lisp(fail, el::make_string("TypeError", false), el::make_string("Converting circular structure to JSON", false));
            inside.push_back(v.bits);
            const std::string in = indent + gap;
            bool any = false;
            if (array_p(v)) {
                out.bytes.push_back('[');
                GcVec all;
                Value* p = nullptr;
                std::int64_t len = 0;
                if (el::nilp(items(v)[5]) && elements(v, p, len)) all.assign(p, p + len);
                else
                    for (Value l = lisp(list, v); el::consp(l); l = el::XCDR(l)) all.push_back(el::XCAR(l));
                for (std::size_t i = 0; i < all.size(); ++i) {
                    if (any) out.bytes.push_back(',');
                    line(in);
                    any = true;
                    if (!write(Qnil, static_cast<std::int64_t>(i), all[i], in)) out.add("null");
                }
                if (any) line(indent);
                out.bytes.push_back(']');
            } else {
                out.bytes.push_back('{');
                GcVec ks;
                keys_of(v, false, false, ks);
                for (std::size_t i = 0; i < ks.size(); ++i) {
                    const Value k = key_value(ks[i]);
                    if (!el::stringp(k)) continue;
                    const Value x = get_el(v, ks[i]);
                    const std::size_t mark = out.bytes.size();
                    if (any) out.bytes.push_back(',');
                    line(in);
                    quote(k);
                    out.add(gap.empty() ? ":" : ": ");
                    if (write(k, 0, x, in)) any = true;
                    else out.bytes.resize(mark);
                }
                if (any) line(indent);
                out.bytes.push_back('}');
            }
            inside.pop_back();
        }
        return true;
    }
};

} // namespace
} // namespace js

EL_INIT(js_lib_json) {

DEFUN("eemacs--js-json-parse", (Value s) -> Value {
    static const Value slow = intern("wjs-json-parse/lisp");
    if (!stringp(s)) return lisp(slow, s);
    const std::string_view text = xstring(s)->sv();
    Reader in{text.data(), text.data() + text.size(), xstring(s)->multibyte(), prototype(N().Object)};
    const Value v = in.value();
    in.space();
    return in.bad || in.p != in.end ? lisp(slow, s) : v;
});
DEFUN("eemacs--js-json-string", (Value v, Opt<Value> replacer, Opt<Value> gap) -> Value {
    static const Value slow = intern("wjs-json-string/lisp");
    const Value g = gap ? *gap : Qnil;
    if ((replacer && !nilp(*replacer)) || !(nilp(g) || (stringp(g) && xstring(g)->size > 0))) return lisp(slow, v, replacer ? *replacer : Qnil, g);
    Writer w;
    if (stringp(g)) {
        w.out.add(g);
        w.gap.assign(xstring(g)->sv());
        w.out.bytes.clear();
    }
    const bool any = w.write(empty(), 0, v, std::string());
    if (w.out.mixed()) return lisp(slow, v, Qnil, g);
    return any ? w.out.make() : Qnil;
});

} // EL_INIT

} // namespace eemacs::elisp
