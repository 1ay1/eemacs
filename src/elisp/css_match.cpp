// eemacs::elisp — which CSS rules match an element, natively.
// web-css.el's wc--matched, wc--match-parts, wc--match-compound and wc--test,
// and the walk of wc-select: the same answers from the same data (the
// document's nodes, the parsed selectors, the engine's tables), without the
// interpreter between.  What is rare (:has, :host, [a~=b i]...) is asked of
// the Lisp function, kept as wc--test/lisp.

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

#include "gc/heap.hpp"
#include "prims/defun.hpp"

namespace el {
Value hash_table_get(Value h, Value k, Value dflt);
void  hash_table_put(Value h, Value k, Value v);
bool  equal(Value a, Value b);
}

namespace eemacs::elisp {

namespace {

using el::Value;

struct Names {
#define X(id, text) Value id = el::intern(text);
    X(attr, "attr") X(not_, "not") X(is, "is") X(hover, "hover") X(active, "active") X(focus, "focus") X(focus_visible, "focus-visible") X(root, "root") X(root_any, "root*")
    X(first_child, "first-child") X(last_child, "last-child") X(only_child, "only-child") X(nth, "nth") X(nth_last, "nth-last")
    X(first_of_type, "first-of-type") X(last_of_type, "last-of-type") X(only_of_type, "only-of-type") X(empty, "empty") X(link, "link") X(any_link, "any-link") X(host, "host")
    X(eq, "=") X(starts, "^=") X(ends, "$=") X(has, "*=") X(word, "~=") X(dash, "|=")
    X(v_host, "wc-host") X(v_hovered, "wc-hovered") X(v_active, "wc-active") X(v_focused, "wc-focused") X(v_indexes, "wc--indexes") X(v_above, "wc--above")
    X(none, "none") X(id, "id") X(href, "href") X(k_host, ":host") X(a, "a") X(area, "area")
    X(l_test, "wc--test/lisp") X(l_classes, "wd-classes") X(l_contained, "wc--contained-p") X(l_clrhash, "clrhash") X(l_same_name, "string-equal-ignore-case") X(l_plist_get, "plist-get")
#undef X
};
[[nodiscard]] const Names& N() {
    static const Names n;
    return n;
}

// A node is a record of 24 (web-html.el).
enum Slot : std::uint8_t { kText = 4, kParent = 7, kFirst = 8, kLast = 9, kPrev = 10, kNext = 11, kType = 12, kTag = 13, kAttrs = 14, kNs = 17, kState = 20, kClasses = 21 };
constexpr std::uint64_t kNodeSize = 24;

[[nodiscard]] Value* items(Value v) { return el::xvector(v)->items(); }
[[nodiscard]] Value at(Value v, std::size_t i) { return items(v)[i]; }
[[nodiscard]] bool node_p(Value v) { return el::recordp(v) && el::xvec(v)->size == kNodeSize; }
[[nodiscard]] bool element_p(Value n) { return at(n, kType) == el::make_fixnum(1); }
[[nodiscard]] bool some(Value v) { return !el::nilp(v); }
[[nodiscard]] Value var(Value sym) { return el::symbol_value(sym); }
template <class... A> [[nodiscard]] Value lisp(Value f, A... a) {
    Value args[] = {a...};
    return el::funcall(f, args, sizeof...(A));
}
[[nodiscard]] Value nth(Value l, int i) {
    for (; i > 0 && el::consp(l); --i) l = el::XCDR(l);
    return el::consp(l) ? el::XCAR(l) : Qnil;
}
[[nodiscard]] Value assq(Value key, Value l) {
    for (; el::consp(l); l = el::XCDR(l))
        if (el::consp(el::XCAR(l)) && el::XCAR(el::XCAR(l)) == key) return el::XCAR(l);
    return Qnil;
}
[[nodiscard]] bool memq(Value x, Value l) {
    for (; el::consp(l); l = el::XCDR(l))
        if (el::XCAR(l) == x) return true;
    return false;
}
[[nodiscard]] Value attribute(Value n, Value name) {
    const Value a = assq(name, at(n, kAttrs));
    return some(a) ? el::XCDR(a) : Qnil;
}
[[nodiscard]] Value classes(Value n) {
    const Value c = at(n, kClasses);
    return c == N().none ? lisp(N().l_classes, n) : c;
}
[[nodiscard]] Value previous(Value n) {
    Value p = at(n, kPrev);
    while (some(p) && !element_p(p)) p = at(p, kPrev);
    return p;
}
[[nodiscard]] Value next(Value n) {
    Value p = at(n, kNext);
    while (some(p) && !element_p(p)) p = at(p, kNext);
    return p;
}
/// wd-host: the element whose shadow root `n` is.
[[nodiscard]] Value host_of(Value n) { return at(n, kType) == el::make_fixnum(11) ? lisp(N().l_plist_get, at(n, kState), N().k_host) : Qnil; }
/// wc--up.
[[nodiscard]] Value up(Value n, Value host) {
    const Value p = at(n, kParent);
    return some(host) && some(p) && at(p, kType) == el::make_fixnum(11) ? host : p;
}
/// wd-follow: the node after `n` in document order, inside `root`.
[[nodiscard]] Value follow(Value n, Value root) {
    if (some(at(n, kFirst))) return at(n, kFirst);
    while (some(n) && n != root && el::nilp(at(n, kNext))) n = at(n, kParent);
    return some(n) && n != root ? at(n, kNext) : Qnil;
}

[[nodiscard]] bool ascii(std::string_view s) {
    return std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}
[[nodiscard]] char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
/// string-equal-ignore-case of two symbols' names.
[[nodiscard]] bool same_name(Value a, Value b) {
    const std::string_view x = el::symbol_name(a), y = el::symbol_name(b);
    if (!ascii(x) || !ascii(y)) return some(lisp(N().l_same_name, el::xsymbol(a)->name, el::xsymbol(b)->name));
    return x.size() == y.size() && std::equal(x.begin(), x.end(), y.begin(), [](char p, char q) { return lower(p) == lower(q); });
}

/// wc--index: `n`'s place (from 1) among its siblings.
[[nodiscard]] std::int64_t index_of(Value n, bool last, bool typed) {
    if (last || typed) {
        std::int64_t i = 1;
        for (Value p = last ? next(n) : previous(n); some(p); p = last ? next(p) : previous(p))
            if (!typed || at(p, kTag) == at(n, kTag)) ++i;
        return i;
    }
    const Value table = var(N().v_indexes);
    if (some(table)) {
        const Value had = el::hash_table_get(table, n, Qnil);
        if (some(had)) return el::xfixnum(had);
    }
    std::int64_t i = 0, r = 0;
    for (Value c = some(at(n, kParent)) ? at(at(n, kParent), kFirst) : Qnil; some(c); c = at(c, kNext)) {
        if (!element_p(c)) continue;
        ++i;
        if (some(table)) el::hash_table_put(table, c, el::make_fixnum(i));
        if (c == n) r = i;
    }
    return r != 0 ? r : 1;
}
/// wc--nth-p: is `i` one of an+b?
[[nodiscard]] bool nth_p(std::int64_t i, Value ab) {
    const std::int64_t a = el::xfixnum(el::XCAR(ab)), b = el::xfixnum(el::XCDR(ab));
    if (a == 0) return i == b;
    const std::int64_t d = i - b;
    return d % a == 0 && d / a >= 0;
}

[[nodiscard]] bool match_parts(Value parts, Value n);

/// Does one of the selectors of list `l` match `n`?
[[nodiscard]] bool any_of(Value l, Value n) {
    for (; el::consp(l); l = el::XCDR(l))
        if (match_parts(at(el::XCAR(l), 1), n)) return true;
    return false;
}

/// wc--test: does `n` pass test `x` of a compound selector?
[[nodiscard]] bool test(Value x, Value n) {
    const Names& s = N();
    const Value kind = el::XCAR(x);
    if (kind == s.attr) {
        const Value a = assq(nth(x, 1), at(n, kAttrs)), op = nth(x, 2);
        if (el::nilp(a)) return false;
        if (el::nilp(op)) return true;
        const Value value = el::XCDR(a), want = nth(x, 3);
        if (some(nth(x, 4)) || !(el::nilp(value) || el::stringp(value)) || !el::stringp(want)) return some(lisp(s.l_test, x, n));
        const std::string_view v = el::nilp(value) ? std::string_view{} : el::xstring(value)->sv(), w = el::xstring(want)->sv();
        if (op == s.eq) return v == w;
        if (op == s.starts) return !w.empty() && v.starts_with(w);
        if (op == s.ends) return !w.empty() && v.ends_with(w);
        if (op == s.has) return !w.empty() && v.find(w) != std::string_view::npos;
        if (op == s.dash) return v == w || (v.size() > w.size() && v.starts_with(w) && v[w.size()] == '-');
        if (op == s.word) {
            const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\n'; };
            for (std::size_t i = 0; i < v.size();) {
                while (i < v.size() && blank(v[i])) ++i;
                std::size_t e = i;
                while (e < v.size() && !blank(v[e])) ++e;
                if (e > i && v.substr(i, e - i) == w) return true;
                i = e;
            }
            return false;
        }
        return false;
    }
    if (kind == s.not_) return !any_of(nth(x, 1), n);
    if (kind == s.is) return any_of(nth(x, 1), n);
    if (kind == s.hover) return memq(n, var(s.v_hovered));
    if (kind == s.active) return memq(n, var(s.v_active));
    if (kind == s.focus || kind == s.focus_visible) return n == var(s.v_focused);
    if (kind == s.root) return some(at(n, kParent)) && at(at(n, kParent), kType) == el::make_fixnum(9);
    if (kind == s.root_any) return true;
    if (kind == s.first_child) return el::nilp(previous(n));
    if (kind == s.last_child) return el::nilp(next(n));
    if (kind == s.only_child) return el::nilp(previous(n)) && el::nilp(next(n));
    if (kind == s.nth && el::nilp(nth(x, 3))) return nth_p(index_of(n, false, some(nth(x, 2))), nth(x, 1));
    if (kind == s.nth_last) return nth_p(index_of(n, true, some(nth(x, 2))), nth(x, 1));
    if (kind == s.first_of_type) return index_of(n, false, true) == 1;
    if (kind == s.last_of_type) return index_of(n, true, true) == 1;
    if (kind == s.only_of_type) return index_of(n, false, true) == 1 && index_of(n, true, true) == 1;
    if (kind == s.empty) {
        Value c = at(n, kFirst);
        while (some(c) && (at(c, kType) == el::make_fixnum(8) || (at(c, kType) == el::make_fixnum(3) && el::stringp(at(c, kText)) && el::xstring(at(c, kText))->sv().empty()))) c = at(c, kNext);
        return el::nilp(c);
    }
    if (kind == s.link || kind == s.any_link) return (at(n, kTag) == s.a || at(n, kTag) == s.area) && some(assq(s.href, at(n, kAttrs)));
    return some(lisp(s.l_test, x, n));
}

/// wc--match-compound: tag, id, classes and tests of `c` against `n`.
[[nodiscard]] bool match_compound(Value c, Value n) {
    const Names& s = N();
    const Value host = var(s.v_host), tag = at(c, 0), id = at(c, 1), want = at(c, 2), tests = at(c, 3);
    if (some(host) && n == host && el::nilp(assq(s.host, tests))) return false;
    if (some(tag) && tag != at(n, kTag) && !(el::nilp(at(n, kNs)) && same_name(tag, at(n, kTag)))) return false;
    if (some(id) && !el::equal(id, attribute(n, s.id))) return false;
    if (some(want)) {
        const Value have = classes(n);
        if (el::nilp(have)) return false;
        for (Value l = want; el::consp(l); l = el::XCDR(l))
            if (!memq(el::XCAR(l), have)) return false;
    }
    for (Value l = tests; el::consp(l); l = el::XCDR(l))
        if (!test(el::XCAR(l), n)) return false;
    return true;
}

/// wc--match-parts: the compounds of a selector, last first, each with what joins it to the next.
bool match_parts(Value parts, Value n) {
    const Value first = el::XCAR(parts), rest = el::XCDR(parts);
    if (!match_compound(el::XCAR(first), n)) return false;
    if (el::nilp(rest)) return true;
    const Value comb = el::XCDR(first), host = var(N().v_host);
    if (comb == el::make_fixnum(' ')) {
        for (Value p = up(n, host); some(p) && element_p(p); p = p == host ? Qnil : up(p, host))
            if (match_parts(rest, p)) return true;
        return false;
    }
    if (comb == el::make_fixnum('>')) {
        const Value p = up(n, host);
        return some(p) && element_p(p) && match_parts(rest, p);
    }
    if (comb == el::make_fixnum('+')) {
        const Value p = previous(n);
        return some(p) && match_parts(rest, p);
    }
    for (Value p = previous(n); some(p); p = previous(p))
        if (match_parts(rest, p)) return true;
    return false;
}

/// wc--above: the classes of what is around `n`, in a table.
[[nodiscard]] Value above(Value n) {
    const Names& s = N();
    const Value keep = var(s.v_above);
    if (el::nilp(keep)) return Qnil;
    Value p = at(n, kParent);
    const Value table = at(keep, 1);
    if (p != at(keep, 0)) {
        items(keep)[0] = p;
        (void)lisp(s.l_clrhash, table);
        while (some(p)) {
            if (element_p(p))
                for (Value c = classes(p); el::consp(c); c = el::XCDR(c)) el::hash_table_put(table, el::XCAR(c), Qt);
            const Value q = at(p, kParent);
            p = some(q) ? q : host_of(p);
        }
    }
    return table;
}

} // namespace

using namespace el;

EL_INIT(css_match) {

DEFUN("eemacs--css-match-parts", (Value parts, Value n) -> Value {
    if (!node_p(n)) xsignal1(intern("wrong-type-argument"), n);
    return boolv(match_parts(parts, n));
});
DEFUN("eemacs--css-match-compound", (Value c, Value n) -> Value {
    if (!node_p(n)) xsignal1(intern("wrong-type-argument"), n);
    return boolv(match_compound(c, n));
});
DEFUN("eemacs--css-test", (Value x, Value n) -> Value {
    if (!node_p(n)) xsignal1(intern("wrong-type-argument"), n);
    return boolv(test(x, n));
});
// The rules that match N (for its PSEUDO element), weakest first.
DEFUN("eemacs--css-matched", (Value e, Value n, Value pseudo) -> Value {
    if (!node_p(n)) xsignal1(intern("wrong-type-argument"), n);
    const Names& s = N();
    enum : std::uint8_t { kIds = 2, kClassRules = 3, kTags = 4, kAny = 5, kAttrRules = 6, kPseudoIds = 7, kPseudoClasses = 8, kPseudoTags = 9, kPseudoAny = 10 };
    const bool part = some(pseudo);
    const Value around = above(n);
    GcVec out;
    const auto try_all = [&](Value l) {
        for (; consp(l); l = XCDR(l)) {
            const Value k = XCAR(l), sel = at(at(k, 2), 0);
            if (some(around)) {
                Value needs = at(k, 1);
                while (consp(needs) && some(hash_table_get(around, XCAR(needs), Qnil))) needs = XCDR(needs);
                if (some(needs)) continue;
            }
            if (at(sel, 2) != pseudo || !match_parts(at(sel, 1), n)) continue;
            if (some(at(k, 3)) && nilp(lisp(s.l_contained, n, at(k, 3)))) continue;
            if (std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
        }
    };
    const Value id = attribute(n, s.id);
    if (some(id)) try_all(hash_table_get(at(e, part ? kPseudoIds : kIds), id, Qnil));
    for (Value c = classes(n); consp(c); c = XCDR(c)) try_all(hash_table_get(at(e, part ? kPseudoClasses : kClassRules), XCAR(c), Qnil));
    try_all(hash_table_get(at(e, part ? kPseudoTags : kTags), at(n, kTag), Qnil));
    if (!part)
        for (Value a = at(n, kAttrs); consp(a); a = XCDR(a)) try_all(hash_table_get(at(e, kAttrRules), XCAR(XCAR(a)), Qnil));
    try_all(at(e, part ? kPseudoAny : kAny));
    // (the Lisp sorts the list it pushed onto, the last found first, and its sort keeps the order of equals)
    std::reverse(out.begin(), out.end());
    std::stable_sort(out.begin(), out.end(), [](Value a, Value b) { return xfixnum(at(a, 0)) < xfixnum(at(b, 0)); });
    GcRoot list(Qnil);
    for (std::size_t i = out.size(); i-- > 0;) list.v = cons(at(out[i], 2), list.v);
    return list.v;
});
// wc-select's walk: the first element under ROOT one of SELS matches, or with ALL every one.
DEFUN("eemacs--css-select", (Value root, Value sels, Value all) -> Value {
    if (!node_p(root)) xsignal1(intern("wrong-type-argument"), root);
    GcRoot out(Qnil), last(Qnil);
    for (Value c = at(root, kFirst); some(c); c = follow(c, root)) {
        if (!element_p(c)) continue;
        bool hit = false;
        for (Value l = sels; consp(l) && !hit; l = XCDR(l)) hit = nilp(at(XCAR(l), 2)) && match_parts(at(XCAR(l), 1), c);
        if (!hit) continue;
        if (nilp(all)) return c;
        const Value cell = cons(c, Qnil);
        if (nilp(last.v)) out.v = cell;
        else xcons(last.v)->cdr = cell;
        last.v = cell;
    }
    return out.v;
});

} // EL_INIT

} // namespace eemacs::elisp
