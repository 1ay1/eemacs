// eemacs::elisp — what running JavaScript does all the time, natively:
// reading and writing properties, arithmetic, comparing, making objects.
// Each is one of web-js.el's functions, whose usual cases are done here; for
// the others it calls that function as it is in Lisp (NAME/lisp).

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <cstdint>
#include <string>
#include <string_view>

#include "compiler/vm_host.hpp"
#include "js_rt.hpp"

namespace eemacs::elisp {

namespace js {

using el::Rest;

const Names& N() {
    static const Names n;
    return n;
}

// ── properties ──────────────────────────────────────────────────────────

/// Object `o`'s own `k` as it is kept, or `none`.
[[nodiscard]] Value own(Value o, Value k, Value none) {
    const Value props = items(o)[2];
    for (Value l = props; el::consp(l); l = el::XCDR(el::XCDR(l))) {
        if (el::XCAR(l) == k) return el::XCAR(el::XCDR(l));
        if (!el::consp(el::XCDR(l))) break;
    }
    return el::hashtablep(props) ? el::hash_table_get(props, k, none) : none;
}
/// The object function `f`'s properties are in, or nil when it has none yet.
[[nodiscard]] Value holder(Value f) {
    // (asked again and again of the same few: the last answers are kept till the next collection, the table being weak)
    struct Known {
        std::uint64_t table, f;
        Value holder;
    };
    static Known known[256];
    static std::uint64_t collected = 0;
    if (collected != el::gc_count) {
        for (Known& c : known) c.f = 0;
        collected = el::gc_count;
    }
    const Value table = el::symbol_value(N().functions);
    Known& c = known[(f.bits >> 4) & 255];
    if (c.f == f.bits && c.table == table.bits) return c.holder;
    const Value h = el::hash_table_get(table, f, Qnil);
    if (!el::nilp(h)) c = {table.bits, f.bits, h};
    return h;
}
/// `k` in `p` or in what it inherits from, for `self`.
[[nodiscard]] Value find(Value p, Value k, Value self) {
    const Names& n = N();
    const Value none = el::symbol_value(n.none);
    Value v = none;
    while (!el::nilp(p)) {
        if (el::recordp(p)) {
            if (!el::nilp(items(p)[5])) v = lisp(items(p)[5], n.get, p, k, self);
            if (v == none) v = own(p, k, none);
            if (v != none) break;
            p = items(p)[1];
        } else {
            const Value h = holder(p);
            if (!el::nilp(h)) v = own(h, k, none);
            if (v == none && (k == n.prototype || k == n.name || k == n.length)) v = lisp(n.function_own, p, k);
            if (v != none) break;
            p = el::nilp(h) ? prototype(n.Function) : items(h)[1];
        }
    }
    if (v == none) return Qnil;
    if (el::recordp(v) && items(v)[0] == n.slot) return el::nilp(items(v)[2]) ? items(v)[1] : lisp(items(v)[2], self);
    return v;
}
[[nodiscard]] Value get_name(Value o, Value k) {
    const Names& n = N();
    if (el::recordp(o)) return size_of(o) == 8 && k == n.length ? items(o)[7] : find(o, k, o);
    if (el::stringp(o)) return k == n.length ? el::make_fixnum(el::xstring(o)->size) : find(prototype(n.String), k, o);
    if (function_p(o)) return find(o, k, o);
    if (el::numberp(o)) return find(prototype(n.Number), k, o);
    if (o == Qt || o == n.false_) return find(prototype(n.Boolean), k, o);
    return lisp(n.l_get, o, k);
}
/// `k` as a property's symbol, or nil when Lisp has to say (an index, a number, an odd name).
[[nodiscard]] Value plain_key(Value k) {
    if (el::stringp(k)) {
        // a key that was a symbol's name a moment ago (for-in, Object.keys) is that symbol
        struct Known {
            std::uint64_t text;
            Value sym;
        };
        static Known known[1024];
        static std::uint64_t collected = 0;
        if (collected != el::gc_count) {
            for (Known& c : known) c.text = 0;
            collected = el::gc_count;
        }
        Known& c = known[(k.bits >> 4) & 1023];
        if (c.text == k.bits && el::xsymbol(c.sym)->name == k) return c.sym;
        const std::string_view s = el::xstring(k)->sv();
        if (s.empty() || s.size() > 200 || s[0] == ':' || (s[0] >= '0' && s[0] <= '9') || s == "nil" || s == "t") return Qnil;
        for (const char ch : s)
            if (static_cast<unsigned char>(ch) >= 0x80) return Qnil;
        const Value sym = el::intern(s);
        if (el::xsymbol(sym)->name == k) c = {k.bits, sym};
        return sym;
    }
    if (!el::symbolp(k) || el::nilp(k) || k == Qt) return Qnil;
    const std::string_view s = el::symbol_name(k);
    return !s.empty() && s[0] == ':' ? Qnil : k;
}
[[nodiscard]] Value get_el(Value o, Value k) {
    if (el::fixnump(k)) {
        const std::int64_t i = el::xfixnum(k);
        if (array_p(o) && el::nilp(items(o)[5]) && i >= 0 && i < el::xfixnum(items(o)[7])) return items(items(o)[4])[i];
        if (el::stringp(o) && i >= 0) {
            const auto* s = el::xstring(o);
            if (i >= s->size) return Qnil;
            const std::string_view b = s->sv();
            if (b.size() == static_cast<std::size_t>(s->size) && static_cast<unsigned char>(b[static_cast<std::size_t>(i)]) < 0x80) return el::make_string(b.substr(static_cast<std::size_t>(i), 1), false);
        }
    } else if (const Value name = plain_key(k); !el::nilp(name)) return get_name(o, name);
    return lisp(N().l_get_el, o, k);
}
/// Give record `o`, which has no `k`, one.
void add(Value o, Value k, Value v) {
    Value& props = items(o)[2];
    if (el::nilp(props)) {
        props = el::list2(k, v);
        return;
    }
    int n = 0;
    Value last = props;
    for (Value l = props; el::consp(l); l = el::XCDR(l)) {
        last = l;
        ++n;
    }
    if (n < 16) {   // (wjs--few)
        el::xcons(last)->cdr = el::list2(k, v);
        return;
    }
    const Value h = el::make_eq_hash_table();
    for (Value l = props; el::consp(l) && el::consp(el::XCDR(l)); l = el::XCDR(el::XCDR(l))) el::hash_table_put(h, el::XCAR(l), el::XCAR(el::XCDR(l)));
    el::hash_table_put(h, k, v);
    items(o)[2] = h;
}
/// Set own `k` of record `o`, whatever it is now (wjs--put-raw).
void put_raw(Value o, Value k, Value v) {
    const Value props = items(o)[2];
    if (el::hashtablep(props)) {
        el::hash_table_put(props, k, v);
        return;
    }
    for (Value l = props; el::consp(l) && el::consp(el::XCDR(l)); l = el::XCDR(el::XCDR(l)))
        if (el::XCAR(l) == k) {
            el::xcons(el::XCDR(l))->car = v;
            return;
        }
    add(o, k, v);
}
/// `o.k = v` where a setter or a fixed property may be in the way (wjs--put-slow): `o` a record with no handler, nothing fixed.
void put_watched(Value o, Value k, Value v) {
    const Names& n = N();
    const Value none = el::symbol_value(n.none);
    bool go = true;
    for (Value p = o; go && !el::nilp(p);) {
        if (!el::recordp(p)) {   // a function: its holder
            const Value h = el::hash_table_get(el::symbol_value(n.functions), p, Qnil);
            p = el::nilp(h) ? prototype(n.Function) : h;
            continue;
        }
        const Value x = own(p, k, none);
        if (x == none) {
            p = items(p)[1];
            continue;
        }
        go = false;
        if (!slot_p(x)) {
            if (p == o) put_raw(o, k, v);
            else go = true;
        } else if (!el::nilp(items(x)[2]) || !el::nilp(items(x)[3])) {
            if (!el::nilp(items(x)[3])) (void)lisp(items(x)[3], o, v);
        } else if ((el::xfixnum(items(x)[4]) & 2) == 0) {
        } else if (p == o) items(x)[1] = v;
        else go = true;
        break;
    }
    if (go) put_raw(o, k, v);
}
[[nodiscard]] Value put_name(Value o, Value k, Value v) {
    const Names& n = N();
    if (!el::recordp(o) || !el::nilp(items(o)[5]) || !el::nilp(items(o)[6]) || (size_of(o) == 8 && k == n.length)) return lisp(n.l_put, o, k, v);
    if (!el::nilp(el::xsymbol(k)->plist) && !el::nilp(el::get(k, n.watched))) {
        put_watched(o, k, v);
        return v;
    }
    const Value props = items(o)[2];
    if (el::hashtablep(props)) {
        el::hash_table_put(props, k, v);
        return v;
    }
    for (Value l = props; el::consp(l) && el::consp(el::XCDR(l)); l = el::XCDR(el::XCDR(l)))
        if (el::XCAR(l) == k) {
            el::xcons(el::XCDR(l))->car = v;
            return v;
        }
    add(o, k, v);
    return v;
}
/// Number `v` as an array of class `cls` keeps it (wjs--coerce); nothing when Lisp has to say.
[[nodiscard]] std::optional<Value> typed(Value cls, Value v) {
    static const struct { Value i8 = el::intern("Int8Array"), u8 = el::intern("Uint8Array"), i16 = el::intern("Int16Array"), u16 = el::intern("Uint16Array"), i32 = el::intern("Int32Array"),
                                u32 = el::intern("Uint32Array"), f64 = el::intern("Float64Array"); } n;
    if (cls == n.f64) return v;
    std::int64_t i = 0;
    if (el::fixnump(v)) i = el::xfixnum(v);
    else if (const double d = el::xfloat(v); d > -9e15 && d < 9e15) i = static_cast<std::int64_t>(d);
    else return std::nullopt;
    if (cls == n.u8) return el::make_fixnum(static_cast<std::uint8_t>(i));
    if (cls == n.i8) return el::make_fixnum(static_cast<std::int8_t>(i));
    if (cls == n.u16) return el::make_fixnum(static_cast<std::uint16_t>(i));
    if (cls == n.i16) return el::make_fixnum(static_cast<std::int16_t>(i));
    if (cls == n.u32) return el::make_fixnum(static_cast<std::uint32_t>(i));
    if (cls == n.i32) return el::make_fixnum(static_cast<std::int32_t>(i));
    return std::nullopt;
}
[[nodiscard]] Value put_el(Value o, Value k, Value v) {
    if (el::fixnump(k)) {
        const std::int64_t i = el::xfixnum(k);
        if (array_p(o) && el::nilp(items(o)[5]) && el::nilp(items(o)[6]) && i >= 0) {
            const std::int64_t len = el::xfixnum(items(o)[7]);
            if (i < len || (i == len && static_cast<std::uint64_t>(i) < size_of(items(o)[4]))) {
                items(items(o)[4])[i] = v;
                if (i == len) items(o)[7] = el::make_fixnum(len + 1);
                return v;
            }
        } else if (array_p(o) && el::nilp(items(o)[5]) && el::consp(items(o)[6]) && plain_number(v)) {   // a typed array that has its numbers itself
            if (const std::optional<Value> as = typed(items(o)[3], v)) {
                if (i >= 0 && i < el::xfixnum(items(o)[7])) items(items(o)[4])[i] = *as;
                return v;
            }
        }
    } else if (const Value name = plain_key(k); !el::nilp(name)) return put_name(o, name, v);
    return lisp(N().l_put_el, o, k, v);
}

// ── values ──────────────────────────────────────────────────────────────

[[nodiscard]] bool truth(Value v) {
    if (el::fixnump(v)) return el::xfixnum(v) != 0;
    if (el::symbolp(v)) return !el::nilp(v) && v != N().false_ && v != N().null;
    if (el::stringp(v)) return el::xstring(v)->size != 0;
    if (el::floatp(v)) return el::xfloat(v) != 0 && !std::isnan(el::xfloat(v));
    if (el::consp(v)) return el::XCDR(v) != el::make_fixnum(0);
    return true;
}
[[nodiscard]] bool same(Value a, Value b) {
    if (plain_number(a) && plain_number(b)) return el::fixnump(a) && el::fixnump(b) ? a == b : real(a) == real(b);
    if (a == b) return true;
    if (el::stringp(a)) return el::stringp(b) && el::xstring(a)->size == el::xstring(b)->size && el::xstring(a)->sv() == el::xstring(b)->sv();
    if (el::consp(a)) return el::consp(b) && same(el::XCDR(a), el::XCDR(b));
    return false;
}
[[nodiscard]] Value fit(std::int64_t v) { return v >= -kWhole && v <= kWhole ? el::make_fixnum(v) : el::make_float(static_cast<double>(v)); }
[[nodiscard]] bool small(Value v) { return el::fixnump(v) && el::xfixnum(v) >= -kWhole && el::xfixnum(v) <= kWhole; }

[[nodiscard]] bool ascii(std::string_view s) {
    for (const char c : s)
        if (static_cast<unsigned char>(c) >= 0x80) return false;
    return true;
}
[[nodiscard]] Value plus(Value a, Value b) {
    if (small(a) && small(b)) return fit(el::xfixnum(a) + el::xfixnum(b));
    if (plain_number(a) && plain_number(b)) return el::make_float(real(a) + real(b));
    if (el::stringp(a) || el::stringp(b)) {
        const Value p = el::stringp(a) ? a : text_of(a), q = el::stringp(b) ? b : text_of(b);
        if (!el::nilp(p) && !el::nilp(q)) {
            const auto *x = el::xstring(p), *y = el::xstring(q);
            if (x->size == 0) return q;
            if (y->size == 0) return p;
            if (x->multibyte() == y->multibyte() || (x->multibyte() ? ascii(y->sv()) : ascii(x->sv()))) {
                return el::make_string_joined(x->sv(), y->sv(), x->size + y->size, x->multibyte() || y->multibyte());
            }
        }
    }
    return lisp(N().l_add, a, b);
}
[[nodiscard]] std::int64_t int32(std::int64_t v) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(v))); }

[[nodiscard]] Value array_of(Value data, std::int64_t n) {
    const Value o = el::make_pvec(el::PVec::Record, 8, Qnil);
    items(o)[0] = N().js;
    items(o)[1] = prototype(N().Array);
    items(o)[3] = N().Array;
    items(o)[4] = data;
    items(o)[7] = el::make_fixnum(n);
    return o;
}
/// An array holding `n` values.
[[nodiscard]] Value make_array(const Value* v, std::int64_t n) {
    const Value data = el::make_vector(n, Qnil);
    for (std::int64_t i = 0; i < n; ++i) items(data)[i] = v[i];
    return array_of(data, n);
}
[[nodiscard]] bool grow(Value a, std::int64_t n) {
    if (n > 50000000) return false;
    const Value v = items(a)[4];
    const std::int64_t had = static_cast<std::int64_t>(size_of(v));
    if (n > had) {
        const Value w = el::make_vector(std::max(n, 8 + 2 * had), Qnil);
        for (std::int64_t i = 0; i < had; ++i) items(w)[i] = items(v)[i];
        items(a)[4] = w;
    }
    items(a)[7] = el::make_fixnum(n);
    return true;
}
[[nodiscard]] Value make_object(Value proto, Value props) {
    const Value o = el::make_pvec(el::PVec::Record, 7, Qnil);
    items(o)[0] = N().js;
    items(o)[1] = proto;
    items(o)[2] = props;
    items(o)[3] = N().Object;
    return o;
}

// (what the byte-code machine calls for all but the plain cases of its own: compiler/vm_host.hpp)
#define EEMACS_JS_HOST2(ID, NAME)                                                                                                            \
    [[nodiscard]] Value ID(Value a, Value b) {                                                                                               \
        static el::Subr* const s = el::xsubr(el::xsymbol(el::intern(NAME))->function);                                                       \
        Value args[] = {a, b};                                                                                                               \
        return s->fn(args, 2);                                                                                                               \
    }
#define EEMACS_JS_HOST1(ID, NAME)                                                                                                            \
    [[nodiscard]] Value ID(Value a) {                                                                                                        \
        static el::Subr* const s = el::xsubr(el::xsymbol(el::intern(NAME))->function);                                                       \
        return s->fn(&a, 1);                                                                                                                 \
    }
namespace {
EEMACS_JS_HOST2(host_sub, "eemacs--js-sub") EEMACS_JS_HOST2(host_mul, "eemacs--js-mul") EEMACS_JS_HOST2(host_div, "eemacs--js-div") EEMACS_JS_HOST2(host_rem, "eemacs--js-rem")
EEMACS_JS_HOST2(host_lt, "eemacs--js-lt") EEMACS_JS_HOST2(host_gt, "eemacs--js-gt") EEMACS_JS_HOST2(host_le, "eemacs--js-le") EEMACS_JS_HOST2(host_ge, "eemacs--js-ge")
EEMACS_JS_HOST2(host_equal, "eemacs--js-equal") EEMACS_JS_HOST2(host_and, "eemacs--js-and") EEMACS_JS_HOST2(host_or, "eemacs--js-or") EEMACS_JS_HOST2(host_xor, "eemacs--js-xor")
EEMACS_JS_HOST2(host_shl, "eemacs--js-shl") EEMACS_JS_HOST2(host_shr, "eemacs--js-shr") EEMACS_JS_HOST2(host_ushr, "eemacs--js-ushr") EEMACS_JS_HOST2(host_in, "eemacs--js-in")
EEMACS_JS_HOST2(host_instanceof, "eemacs--js-instanceof")
EEMACS_JS_HOST1(host_typeof, "eemacs--js-typeof") EEMACS_JS_HOST1(host_inc, "eemacs--js-inc") EEMACS_JS_HOST1(host_dec, "eemacs--js-dec") EEMACS_JS_HOST1(host_to_number, "eemacs--js-to-number")
EEMACS_JS_HOST1(host_number, "eemacs--js-number") EEMACS_JS_HOST1(host_global_ref, "eemacs--js-global-ref")
[[nodiscard]] Value host_same(Value a, Value b) { return el::boolv(same(a, b)); }
} // namespace
#undef EEMACS_JS_HOST2
#undef EEMACS_JS_HOST1

} // namespace js

using namespace el;
using namespace js;

EL_INIT(js_runtime) {

{
    using H = VmHost;
    VmHost& h = vm_host;
    h.truth = truth;
    h.get = get_name;
    h.put = put_name;
    h.no = N().false_;
    h.null = N().null;
    h.whole = kWhole;
    h.op2[H::Add] = plus;
    h.op2[H::Sub] = host_sub;
    h.op2[H::Mul] = host_mul;
    h.op2[H::Div] = host_div;
    h.op2[H::Rem] = host_rem;
    h.op2[H::Lt] = host_lt;
    h.op2[H::Gt] = host_gt;
    h.op2[H::Le] = host_le;
    h.op2[H::Ge] = host_ge;
    h.op2[H::Same] = host_same;
    h.op2[H::Equal] = host_equal;
    h.op2[H::And] = host_and;
    h.op2[H::Or] = host_or;
    h.op2[H::Xor] = host_xor;
    h.op2[H::Shl] = host_shl;
    h.op2[H::Shr] = host_shr;
    h.op2[H::Ushr] = host_ushr;
    h.op2[H::GetEl] = get_el;
    h.op2[H::In] = host_in;
    h.op2[H::InstanceOf] = host_instanceof;
    h.op1[H::Typeof] = host_typeof;
    h.op1[H::Inc] = host_inc;
    h.op1[H::Dec] = host_dec;
    h.op1[H::ToNumber] = host_to_number;
    h.op1[H::Number] = host_number;
    h.op1[H::GlobalRef] = host_global_ref;
    h.op3[H::PutEl] = put_el;
}

DEFUN("eemacs--js-get", (Value o, Value k) -> Value { return get_name(o, k); });
DEFUN("eemacs--js-get-method", (Value o, Value k) -> Value { return get_name(o, k); });
DEFUN("eemacs--js-get-el", (Value o, Value k) -> Value { return get_el(o, k); });
DEFUN("eemacs--js-get-method-el", (Value o, Value k) -> Value { return get_el(o, k); });
DEFUN("eemacs--js-put", (Value o, Value k, Value v) -> Value { return put_name(o, k, v); });
DEFUN("eemacs--js-put-el", (Value o, Value k, Value v) -> Value { return put_el(o, k, v); });
DEFUN("eemacs--js-true", (Value v) -> bool { return truth(v); });
DEFUN("eemacs--js-same", (Value a, Value b) -> bool { return same(a, b); });
DEFUN("eemacs--js-equal", (Value a, Value b) -> Value {
    const auto nothing = [](Value v) { return nilp(v) || v == N().null; };
    if (same(a, b) || (nothing(a) && nothing(b))) return Qt;
    if (nothing(a) || nothing(b) || (plain_number(a) && plain_number(b)) || (stringp(a) && stringp(b)) || (object_p(a) && object_p(b))) return Qnil;
    return lisp(N().l_equal, a, b);
});
DEFUN("eemacs--js-add", (Value a, Value b) -> Value { return plus(a, b); });
DEFUN("eemacs--js-sub", (Value a, Value b) -> Value {
    if (small(a) && small(b)) return fit(xfixnum(a) - xfixnum(b));
    return plain_number(a) && plain_number(b) ? make_float(real(a) - real(b)) : lisp(N().l_sub, a, b);
});
DEFUN("eemacs--js-mul", (Value a, Value b) -> Value {
    if (small(a) && small(b)) {
        const std::int64_t x = xfixnum(a), y = xfixnum(b);
        if ((x == 0 && y < 0) || (y == 0 && x < 0)) return make_float(-0.0);
        std::int64_t r = 0;
        return __builtin_mul_overflow(x, y, &r) ? make_float(static_cast<double>(x) * static_cast<double>(y)) : fit(r);
    }
    return plain_number(a) && plain_number(b) ? make_float(real(a) * real(b)) : lisp(N().l_mul, a, b);
});
DEFUN("eemacs--js-div", (Value a, Value b) -> Value {
    if (small(a) && small(b) && xfixnum(b) != 0 && xfixnum(a) % xfixnum(b) == 0 && !(xfixnum(a) == 0 && xfixnum(b) < 0)) return make_fixnum(xfixnum(a) / xfixnum(b));
    return plain_number(a) && plain_number(b) ? make_float(real(a) / real(b)) : lisp(N().l_div, a, b);
});
DEFUN("eemacs--js-rem", (Value a, Value b) -> Value {
    if (small(a) && small(b) && xfixnum(b) != 0) {
        const std::int64_t r = xfixnum(a) % xfixnum(b);
        return r == 0 && xfixnum(a) < 0 ? make_float(-0.0) : make_fixnum(r);
    }
    return plain_number(a) && plain_number(b) ? make_float(std::fmod(real(a), real(b))) : lisp(N().l_rem, a, b);
});
DEFUN("eemacs--js-inc", (Value a) -> Value { return small(a) ? fit(xfixnum(a) + 1) : floatp(a) ? make_float(xfloat(a) + 1) : lisp(N().l_inc, a); });
DEFUN("eemacs--js-dec", (Value a) -> Value { return small(a) ? fit(xfixnum(a) - 1) : floatp(a) ? make_float(xfloat(a) - 1) : lisp(N().l_dec, a); });

#define EEMACS_JS_COMPARE(NAME, OP, SLOW)                                                                                                    \
    DEFUN(NAME, (Value a, Value b) -> Value {                                                                                                 \
        if (fixnump(a) && fixnump(b)) return boolv(xfixnum(a) OP xfixnum(b));                                                                 \
        return plain_number(a) && plain_number(b) ? boolv(real(a) OP real(b)) : lisp(N().SLOW, a, b);                                         \
    });
EEMACS_JS_COMPARE("eemacs--js-lt", <, l_lt)
EEMACS_JS_COMPARE("eemacs--js-gt", >, l_gt)
EEMACS_JS_COMPARE("eemacs--js-le", <=, l_le)
EEMACS_JS_COMPARE("eemacs--js-ge", >=, l_ge)
#undef EEMACS_JS_COMPARE

#define EEMACS_JS_BITS(NAME, FORM, SLOW)                                                                                                     \
    DEFUN(NAME, (Value a, Value b) -> Value {                                                                                                 \
        if (!fixnump(a) || !fixnump(b)) return lisp(N().SLOW, a, b);                                                                          \
        const std::int64_t x = int32(xfixnum(a)), y = int32(xfixnum(b));                                                                      \
        return make_fixnum(FORM);                                                                                                             \
    });
EEMACS_JS_BITS("eemacs--js-and", x & y, l_and)
EEMACS_JS_BITS("eemacs--js-or", x | y, l_or)
EEMACS_JS_BITS("eemacs--js-xor", x ^ y, l_xor)
EEMACS_JS_BITS("eemacs--js-shl", int32(static_cast<std::int64_t>(static_cast<std::uint64_t>(x) << (y & 31))), l_shl)
EEMACS_JS_BITS("eemacs--js-shr", x >> (y & 31), l_shr)
EEMACS_JS_BITS("eemacs--js-ushr", static_cast<std::int64_t>(static_cast<std::uint32_t>(x) >> (y & 31)), l_ushr)
#undef EEMACS_JS_BITS

DEFUN("eemacs--js-global-ref", (Value k) -> Value {
    const Names& n = N();
    if (const Value b = hash_table_get(symbol_value(n.lexical), k, Qnil); consp(b)) return XCAR(b);
    const Value none = symbol_value(n.none), g = symbol_value(n.global);
    if (!recordp(g)) return lisp(n.l_global_ref, k);
    const Value v = own(g, k, none);
    if (v == none) return lisp(n.l_global_ref, k);   // (inherited, or not there at all)
    if (!slot_p(v)) return v;
    return nilp(items(v)[2]) ? items(v)[1] : lisp(items(v)[2], g);
});
DEFUN("eemacs--js-array", (Rest r) -> Value { return make_array(r.p, r.n); });
DEFUN("eemacs--js-object", (Rest r) -> Value {
    bool plain = r.n <= 16;
    for (std::int64_t i = 0; plain && i < r.n; i += 2)
        for (std::int64_t j = 0; j < i; j += 2) plain = plain && r[i] != r[j];
    if (!plain) return funcall(N().l_object, r.p, r.n);
    Value props = Qnil;
    for (std::int64_t i = r.n; i-- > 0;) props = cons(r[i], props);
    return make_object(prototype(N().Object), props);
});
DEFUN("eemacs--js-new", (Value f, Rest r) -> Value {
    // a function or a class that extends nothing: what it is given is a new object
    constexpr std::int64_t kMost = 15;
    if (closurep(f) && size_of(f) > 4 && r.n <= kMost) {
        const Value m = xclosure(f)->slots()[4];
        if (recordp(m) && size_of(m) == 10 && items(m)[0] == N().meta && (nilp(items(m)[3]) || items(m)[3] == N().class_) && nilp(items(m)[9])) {
            const Value p = get_name(f, N().prototype);
            std::array<Value, kMost + 1> args{};
            args[0] = make_object(object_p(p) ? p : prototype(N().Object), Qnil);
            for (std::int64_t i = 0; i < r.n; ++i) args[static_cast<std::size_t>(i) + 1] = r[i];
            const Value o = args[0], v = funcall(f, args.data(), r.n + 1);
            return object_p(v) ? v : o;
        }
    }
    Value l = Qnil;
    for (std::int64_t i = r.n; i-- > 0;) l = cons(r[i], l);
    return lisp(intern("wjs-construct"), f, l, f);
});

DEFUN("eemacs--js-typeof", (Value v) -> Value {
    static Value names[6];
    static bool made = false;
    if (!made) {
        const char* const text[] = {"undefined", "string", "number", "boolean", "object", "function"};
        for (std::size_t i = 0; i < 6; ++i) staticpro(&(names[i] = make_string(text[i], false)));
        made = true;
    }
    if (nilp(v)) return names[0];
    if (stringp(v)) return names[1];
    if (plain_number(v)) return names[2];
    if (v == Qt || v == N().false_) return names[3];
    if (v == N().null) return names[4];
    if (function_p(v)) return names[5];
    return recordp(v) && items(v)[3] != intern("CallableProxy") ? names[4] : lisp(N().l_typeof, v);
});
DEFUN("eemacs--js-key-of", (Value v) -> Value {
    if (fixnump(v)) return v;
    if (const Value k = plain_key(v); !nilp(k)) return k;
    return lisp(N().l_key_of, v);
});
DEFUN("eemacs--js-number", (Value v) -> Value { return plain_number(v) ? v : v == Qt ? make_fixnum(1) : v == N().false_ || v == N().null ? make_fixnum(0) : lisp(N().l_number, v); });
DEFUN("eemacs--js-to-number", (Value v) -> Value { return plain_number(v) ? v : v == Qt ? make_fixnum(1) : v == N().false_ || v == N().null ? make_fixnum(0) : lisp(N().l_to_number, v); });
DEFUN("eemacs--js-in", (Value k, Value o) -> Value {
    // a name in plain objects all the way up: the usual question
    const Value name = fixnump(k) ? Qnil : plain_key(k);
    if (nilp(name) || name == N().length) return lisp(N().l_in, k, o);
    const Value none = symbol_value(N().none);
    for (Value p = o; !nilp(p); p = items(p)[1]) {
        if (!recordp(p) || !nilp(items(p)[5])) return lisp(N().l_in, k, o);
        if (own(p, name, none) != none) return Qt;
    }
    return Qnil;
});
DEFUN("eemacs--js-instanceof", (Value o, Value f) -> Value {
    if (!closurep(f) || !nilp(get_name(f, N().has_instance))) return lisp(N().l_instanceof, o, f);
    if (!recordp(o)) return object_p(o) ? lisp(N().l_instanceof, o, f) : Qnil;
    const Value p = get_name(f, N().prototype);
    for (Value x = items(o)[1]; !nilp(x); x = items(x)[1]) {
        if (x == p) return Qt;
        if (!recordp(x)) return lisp(N().l_instanceof, o, f);
    }
    return Qnil;
});
DEFUN("eemacs--js-list-array", (Value l) -> Value {
    std::int64_t n = 0;
    for (Value x = l; consp(x); x = XCDR(x)) ++n;
    const Value a = make_array(nullptr, 0);
    GcRoot keep(a);
    const Value data = make_vector(n, Qnil);
    std::int64_t i = 0;
    for (Value x = l; consp(x); x = XCDR(x)) items(data)[i++] = XCAR(x);
    items(a)[4] = data;
    items(a)[7] = make_fixnum(n);
    return a;
});
DEFUN("eemacs--js-call", (Value f, Value self, Rest r) -> Value {
    constexpr std::int64_t kMost = 15;
    if (!function_p(f) || r.n > kMost) {
        Value l = Qnil;
        for (std::int64_t i = r.n; i-- > 0;) l = cons(r[i], l);
        Value args[] = {N().l_call, f, self, l};
        return funcall(intern("apply"), args, 4);
    }
    std::array<Value, kMost + 1> args{};
    args[0] = self;
    for (std::int64_t i = 0; i < r.n; ++i) args[static_cast<std::size_t>(i) + 1] = r[i];
    return funcall(f, args.data(), r.n + 1);
});

} // EL_INIT

} // namespace eemacs::elisp
