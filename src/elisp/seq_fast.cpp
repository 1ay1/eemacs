// eemacs::elisp — seq.el's searches over lists and vectors, natively.
// seq-some, seq-find, seq-every-p and seq-position leave their loop with a
// Lisp `throw`, which is a C++ exception here and costs microseconds each; a
// page asks them hundreds of thousands of times.  These give the same answers
// with a plain loop, and hand any other kind of sequence to seq.el's own
// function, kept as NAME/generic.

#include <cstdint>
#include <string>

#include "gc/heap.hpp"
#include "prims/defun.hpp"

namespace eemacs::elisp {

namespace {

using el::Value;

[[nodiscard]] bool plain(Value s) { return el::nilp(s) || el::consp(s) || el::vectorp(s); }
[[nodiscard]] Value call(Value f, Value a) { return el::funcall(f, &a, 1); }
[[nodiscard]] Value generic(const char* name, Value* args, std::int64_t n) { return el::funcall(el::intern(name), args, n); }

/// Each of `s` (a list or a vector) to `f`, until it says to stop.
template <class F> void each(Value s, F&& f) {
    if (el::vectorp(s)) {
        for (std::uint64_t i = 0; i < el::xvec(s)->size; ++i)
            if (!f(el::xvector(s)->items()[i])) return;
        return;
    }
    el::GcRoot rest(s);
    while (el::consp(rest.v)) {
        const Value x = el::XCAR(rest.v);
        rest.v = el::XCDR(rest.v);
        if (!f(x)) return;
    }
}

[[nodiscard]] Value filter(Value pred, Value s, bool keep) {
    el::GcRoot head(Qnil), tail(Qnil);
    each(s, [&](Value x) {
        if (el::nilp(call(pred, x)) != keep) {
            const Value c = el::cons(x, Qnil);
            if (el::nilp(tail.v)) head.v = c;
            else el::xcons(tail.v)->cdr = c;
            tail.v = c;
        }
        return true;
    });
    return head.v;
}

} // namespace

using namespace el;

EL_INIT(seq_fast) {

// A language server's semantic tokens are five numbers each (lines down from
// the token before, columns, length, type, modifiers), the whole file's in
// one vector. To colour a screenful, eglot walks them from the first, moving
// point a line at a time: at the end of a 10 000 line file that is 50 000
// tokens for 200 wanted. This finds where LINE's begin: (INDEX . ITS-LINE)
// of the first token on LINE (from 0) or after it, nil when there is none.
DEFUN("eemacs--semtok-skip", (Value data, Value line) -> Value {
    if (!vectorp(data) || !fixnump(line)) return Qnil;
    const Value* v = xvector(data)->items();
    const std::uint64_t n = xvec(data)->size;
    const std::int64_t want = xfixnum(line);
    std::int64_t at = 0;
    for (std::uint64_t i = 0; i + 4 < n; i += 5) {
        if (!fixnump(v[i])) return Qnil;
        at += xfixnum(v[i]);
        if (at >= want) return cons(make_fixnum(std::int64_t(i)), make_fixnum(at));
    }
    return Qnil;
});

DEFUN("eemacs--seq-some", (Value pred, Value s) -> Value {
    if (!plain(s)) { Value a[] = {pred, s}; return generic("seq-some/generic", a, 2); }
    Value got = Qnil;
    each(s, [&](Value x) { got = call(pred, x); return nilp(got); });
    return got;
});
DEFUN("eemacs--seq-find", (Value pred, Value s, Opt<Value> dflt) -> Value {
    if (!plain(s)) { Value a[] = {pred, s, dflt.value_or(Qnil)}; return generic("seq-find/generic", a, 3); }
    Value got = dflt.value_or(Qnil);
    each(s, [&](Value x) {
        if (nilp(call(pred, x))) return true;
        got = x;
        return false;
    });
    return got;
});
DEFUN("eemacs--seq-every-p", (Value pred, Value s) -> Value {
    if (!plain(s)) { Value a[] = {pred, s}; return generic("seq-every-p/generic", a, 2); }
    Value all = Qt;
    each(s, [&](Value x) {
        if (!nilp(call(pred, x))) return true;
        all = Qnil;
        return false;
    });
    return all;
});
DEFUN("eemacs--seq-position", (Value s, Value elt, Opt<Value> testfn) -> Value {
    const Value test = testfn.value_or(Qnil);
    if (!plain(s)) { Value a[] = {s, elt, test}; return generic("seq-position/generic", a, 3); }
    const Value same = nilp(test) ? intern("equal") : test;
    std::int64_t i = 0;
    Value at = Qnil;
    each(s, [&](Value x) {
        Value a[] = {x, elt};
        if (!nilp(funcall(same, a, 2))) { at = make_fixnum(i); return false; }
        ++i;
        return true;
    });
    return at;
});
DEFUN("eemacs--seq-filter", (Value pred, Value s) -> Value {
    if (!plain(s)) { Value a[] = {pred, s}; return generic("seq-filter/generic", a, 2); }
    return filter(pred, s, true);
});
DEFUN("eemacs--seq-remove", (Value pred, Value s) -> Value {
    if (!plain(s)) { Value a[] = {pred, s}; return generic("seq-remove/generic", a, 2); }
    return filter(pred, s, false);
});
// Once seq.el is there: its functions become NAME/generic and these take the names.
DEFUN("eemacs--seq-install", () -> Value {
    static const char* const names[] = {"seq-some", "seq-find", "seq-every-p", "seq-position", "seq-filter", "seq-remove"};
    for (const char* name : names) {
        const Value sym = intern(name), kept = intern((std::string(name) + "/generic").c_str()), ours = intern((std::string("eemacs--") + name).c_str());
        Value a[] = {kept, Qnil};
        if (!nilp(funcall(intern("fboundp"), a, 1))) continue;
        a[0] = sym;
        if (nilp(funcall(intern("fboundp"), a, 1))) return Qnil;
        const Value was = funcall(intern("symbol-function"), a, 1);
        GcRoot hold(was);
        a[0] = kept, a[1] = was;
        (void)funcall(intern("fset"), a, 2);
        a[0] = ours;
        a[1] = funcall(intern("symbol-function"), a, 1);
        a[0] = sym;
        (void)funcall(intern("fset"), a, 2);
    }
    return Qt;
});

} // EL_INIT

} // namespace eemacs::elisp
