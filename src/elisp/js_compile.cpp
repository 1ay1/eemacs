// eemacs::elisp — JavaScript's trees (js_parse.cpp) as byte-code: what
// lisp/web/web-js-compile.el does and explains, natively, function by function
// as it does it. The two give the same code; that file is the model.

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <cstdlib>

#include "compiler/vm_host.hpp"
#include "gc/heap.hpp"
#include "prims/defun.hpp"

#include "js_parse.hpp"

namespace el {
Value hash_table_get(Value h, Value k, Value dflt);
void  hash_table_put(Value h, Value k, Value v);
Value make_eq_hash_table();
}

namespace eemacs::elisp {

namespace {

using el::Value;

// ── names ───────────────────────────────────────────────────────────────

/// What a tree's node is, by its head.
enum class T : std::uint8_t {
    none, id, num, str, regex, bigint, null, true_, false_, empty, break_, continue_, privname, importmeta, this_, newtarget, super, call, func, fdecl, cdecl, class_, assign,
    update, var, forof, forin, try_, object, pobj, switch_, label, with, tmpl, tagged, priv, hasprivate, export_, import, exportfrom, member, binary, logical, unary, cond, seq,
    new_, array, chain, spread, expr, block, if_, for_, while_, dowhile, return_, throw_, pdef, prest, parr, computed, yield, await, deffield, exportdefault, importcall, prop,
    cover, get, set, method, field, static_, exportboxes, count
};
constexpr std::array<std::string_view, static_cast<std::size_t>(T::count)> kHeads{
    "", "id", "num", "str", "regex", "bigint", "null", "true", "false", "empty", "break", "continue", "privname", "importmeta", "this", "newtarget", "super", "call", "func", "fdecl",
    "cdecl", "class", "assign", "update", "var", "forof", "forin", "try", "object", "pobj", "switch", "label", "with", "tmpl", "tagged", "private", "hasprivate", "export", "import",
    "exportfrom", "member", "binary", "logical", "unary", "cond", "seq", "new", "array", "chain", "spread", "expr", "block", "if", "for", "while", "dowhile", "return", "throw", "pdef",
    "prest", "parr", "computed", "yield", "await", "deffield", "exportdefault", "importcall", "prop", "cover", "get", "set", "method", "field", "static", "exportboxes"};

struct Heads {
    std::array<Value, static_cast<std::size_t>(T::count)>  sym{};
    std::array<std::pair<std::uint64_t, T>, 512>           slots{};
    Heads() {
        for (std::size_t i = 1; i < sym.size(); ++i) {
            sym[i] = el::intern(kHeads[i]);
            std::size_t k = place(sym[i]);
            while (slots[k].second != T::none) k = (k + 1) % slots.size();
            slots[k] = {sym[i].bits, static_cast<T>(i)};
        }
    }
    [[nodiscard]] static std::size_t place(Value v) { return (v.bits >> 4) * 0x9E3779B97F4A7C15ull >> 55; }
    [[nodiscard]] T of(Value v) const {
        for (std::size_t k = place(v); slots[k].second != T::none; k = (k + 1) % slots.size())
            if (slots[k].first == v.bits) return slots[k].second;
        return T::none;
    }
};
[[nodiscard]] const Heads& heads() {
    static const Heads h;
    return h;
}
[[nodiscard]] Value sym(T t) { return heads().sym[static_cast<std::size_t>(t)]; }

struct Words {
#define X(id, text) Value id = el::intern(text);
    X(this_, "%this") X(nt, "%nt") X(home, "%home") X(fn, "%fn") X(fields, "%fields") X(args, "%args") X(default_, "%default") X(export_, "%export")
    X(arguments, "arguments") X(undefined, "undefined") X(k_null, ":null") X(k_false, ":false") X(var, "var") X(let, "let") X(const_, "const") X(void_, "void") X(typeof_, "typeof")
    X(delete_, "delete") X(eq, "=") X(plus2, "++") X(minus, "-") X(plus, "+") X(tilde, "~") X(bang, "!") X(eq3, "===") X(ne3, "!==") X(eq2, "==") X(ne, "!=") X(andand, "&&")
    X(oror, "||") X(quest2, "??") X(both_eq, "&&=") X(either_eq, "||=") X(quest_eq, "?\?=") X(default_case, "default") X(derived, "derived") X(class_, "class") X(gen, "gen") X(async, "async")
    X(asyncgen, "asyncgen") X(arrow, "arrow") X(method, "method") X(meta, "wjs-meta") X(await, "await") X(yield, "yield") X(done, "done") X(throw_, "throw") X(big, "big") X(cons, "cons")
    X(append, "append") X(apply, "apply") X(nthcdr, "nthcdr") X(error, "error") X(capture, "capture") X(make_closure, "make-closure") X(iter_done, "wjs--done")
    X(k_arrow, ":arrow") X(k_async, ":async") X(k_gen, ":gen") X(k_beg, ":beg") X(k_end, ":end") X(k_method, ":method") X(k_class, ":class") X(k_fields, ":fields") X(k_declared, ":declared")
    X(f_get, "wjs-get") X(f_get_el, "wjs-get-el") X(f_put, "wjs-put") X(f_put_el, "wjs-put-el") X(f_get_method, "wjs-get-method") X(f_get_method_el, "wjs-get-method-el")
    X(f_put_hidden, "wjs-put-hidden") X(f_super_get, "wjs-super-get") X(f_with_p, "wjs-with-p") X(f_import_ref, "wjs-import-ref") X(f_window, "wjs-window") X(f_this, "wjs-this")
    X(f_global_soft, "wjs-global-soft") X(f_global_ref, "wjs-global-ref") X(f_global_set, "wjs-global-set") X(f_global_typeof, "wjs-global-typeof") X(f_throw_error, "wjs-throw-error")
    X(f_lazy, "wjs-lazy-closure") X(f_generator, "wjs-generator-closure") X(f_new_target, "wjs-take-new-target") X(f_arguments, "wjs-arguments") X(f_list_array, "wjs-list-array")
    X(f_throw, "wjs-throw") X(f_iter_close, "wjs-iter-close") X(f_to_object, "wjs-to-object") X(f_define, "wjs-define") X(f_define_hidden, "wjs-define-hidden")
    X(f_async_iter, "wjs-async-iter") X(f_iter, "wjs-iter") X(f_iter_result, "wjs-iter-result") X(f_async_iter_next, "wjs-async-iter-next") X(f_iter_next, "wjs-iter-next")
    X(f_iter_value, "wjs-iter-value") X(f_iter_rest, "wjs-iter-rest") X(f_iter_step, "wjs-iter-step") X(f_for_in_keys, "wjs-for-in-keys") X(f_caught, "wjs-caught") X(f_rethrow, "wjs-rethrow")
    X(f_need_object, "wjs-need-object") X(f_object_rest, "wjs-object-rest") X(f_same, "wjs-same") X(f_true, "wjs-true") X(f_delete, "wjs-delete") X(f_has_own, "wjs-has-own")
    X(f_equal, "wjs-equal") X(f_inc, "wjs-inc") X(f_dec, "wjs-dec") X(f_new, "wjs-new") X(f_number, "wjs-number") X(f_step_before, "wjs-step-before") X(f_step_after, "wjs-step-after")
    X(f_typeof, "wjs-typeof") X(f_negate, "wjs-negate") X(f_to_number, "wjs-to-number") X(f_not, "wjs-not") X(f_literal, "wjs-literal") X(f_array, "wjs-array") X(f_template, "wjs-template")
    X(f_template_object, "wjs-template-object") X(f_regexp, "wjs-regexp") X(f_import, "wjs-import") X(f_import_meta, "wjs-import-meta") X(f_spread, "wjs-spread")
    X(f_super_call, "wjs-super-call") X(f_init_fields, "wjs-init-fields") X(f_object, "wjs-object") X(f_copy_props, "wjs-copy-props") X(f_set_proto, "wjs-set-proto")
    X(f_getter, "wjs-define-getter") X(f_setter, "wjs-define-setter") X(f_class, "wjs-class") X(f_hidden_getter, "wjs-define-hidden-getter") X(f_hidden_setter, "wjs-define-hidden-setter")
    X(f_declare_lexical, "wjs-declare-lexical") X(f_declare_var, "wjs-declare-var") X(obarray, "wjs-obarray") X(intern_, "intern") X(format, "format")
#undef X
    std::vector<std::pair<Value, Value>> arithmetic, assigning, testing;   // operator → function
    Value nothing, caught, empty_name, default_name, type_error, proto_name, constructor_name;
    Words() {
        const auto fill = [](auto& to, std::initializer_list<std::pair<const char*, const char*>> l, const char* more) {
            for (const auto& [op, f] : l) to.emplace_back(el::intern(std::string(op) + more), el::intern(f));
        };
        const std::initializer_list<std::pair<const char*, const char*>> ops{{"+", "wjs-add"}, {"-", "wjs-sub"}, {"*", "wjs-mul"}, {"/", "wjs-div"}, {"%", "wjs-rem"}, {"**", "wjs-pow"},
            {"&", "wjs-and"}, {"|", "wjs-or"}, {"^", "wjs-xor"}, {"<<", "wjs-shl"}, {">>", "wjs-shr"}, {">>>", "wjs-ushr"}};
        fill(arithmetic, ops, "");
        fill(assigning, ops, "=");
        fill(testing, {{"<", "wjs-lt"}, {">", "wjs-gt"}, {"<=", "wjs-le"}, {">=", "wjs-ge"}, {"==", "wjs-equal"}, {"in", "wjs-in"}, {"instanceof", "wjs-instanceof"}}, "");
        nothing = el::list2(Qnil, k_null);
        caught = el::list1(error);
        empty_name = el::make_string("", false);
        default_name = el::make_string("default", false);
        type_error = el::make_string("TypeError", false);
        for (Value* v : {&nothing, &caught, &empty_name, &default_name, &type_error}) el::staticpro(v);
    }
};
[[nodiscard]] const Words& W() {
    static const Words w;
    return w;
}
/// What the byte-code machine does itself (compiler/vm_host.hpp) in place of a call of one of web-js.el's functions.
struct Host {
    int op = 0, which = 0, args = 0;
};
[[nodiscard]] const Host* host_of(Value f) {
    using H = el::VmHost;
    static const bool plain = std::getenv("EEMACS_JS_PLAIN") != nullptr;   // (to compare: every one a call, as it was)
    static const std::unordered_map<std::uint64_t, Host> all = [] {
        std::unordered_map<std::uint64_t, Host> m;
        const auto add = [&](const char* name, int op, int which, int args) { m.emplace(el::intern(name).bits, Host{op, which, args}); };
        add("wjs-true", 184, 0, 1);
        add("wjs-get", 185, 0, 2);
        add("wjs-get-method", 185, 0, 2);
        const std::pair<const char*, int> two[] = {{"wjs-add", H::Add}, {"wjs-sub", H::Sub}, {"wjs-mul", H::Mul}, {"wjs-div", H::Div}, {"wjs-rem", H::Rem}, {"wjs-lt", H::Lt}, {"wjs-gt", H::Gt},
            {"wjs-le", H::Le}, {"wjs-ge", H::Ge}, {"wjs-same", H::Same}, {"wjs-equal", H::Equal}, {"wjs-and", H::And}, {"wjs-or", H::Or}, {"wjs-xor", H::Xor}, {"wjs-shl", H::Shl},
            {"wjs-shr", H::Shr}, {"wjs-ushr", H::Ushr}, {"wjs-get-el", H::GetEl}, {"wjs-get-method-el", H::GetEl}, {"wjs-in", H::In}, {"wjs-instanceof", H::InstanceOf}};
        for (const auto& [name, which] : two) add(name, 187, which, 2);
        const std::pair<const char*, int> one[] = {{"wjs-typeof", H::Typeof}, {"wjs-inc", H::Inc}, {"wjs-dec", H::Dec}, {"wjs-to-number", H::ToNumber}, {"wjs-number", H::Number},
            {"wjs-global-ref", H::GlobalRef}};
        for (const auto& [name, which] : one) add(name, 188, which, 1);
        add("wjs-put-el", 189, H::PutEl, 3);
        return m;
    }();
    if (plain || el::vm_host.get == nullptr) return nullptr;
    const auto it = all.find(f.bits);
    return it == all.end() ? nullptr : &it->second;
}
[[nodiscard]] Value among(const std::vector<std::pair<Value, Value>>& l, Value op) {
    for (const auto& [k, v] : l)
        if (k == op) return v;
    return Qnil;
}

// ── trees ───────────────────────────────────────────────────────────────

[[nodiscard]] Value nth(Value l, int n) {
    for (; n > 0 && el::consp(l); --n) l = el::XCDR(l);
    return el::consp(l) ? el::XCAR(l) : Qnil;
}
[[nodiscard]] T head(Value x) { return el::consp(x) && el::symbolp(el::XCAR(x)) ? heads().of(el::XCAR(x)) : T::none; }
[[nodiscard]] int length(Value l) {
    int n = 0;
    for (; el::consp(l); l = el::XCDR(l)) ++n;
    return n;
}
template <class F> void each(Value l, F&& f) {
    for (; el::consp(l); l = el::XCDR(l)) f(el::XCAR(l));
}
template <class F> [[nodiscard]] bool some(Value l, F&& f) {
    for (; el::consp(l); l = el::XCDR(l))
        if (f(el::XCAR(l))) return true;
    return false;
}
[[nodiscard]] Value plist(Value l, Value k) {
    for (; el::consp(l) && el::consp(el::XCDR(l)); l = el::XCDR(el::XCDR(l)))
        if (el::XCAR(l) == k) return el::XCAR(el::XCDR(l));
    return Qnil;
}
[[nodiscard]] bool is_text(Value v, std::string_view s) { return el::stringp(v) && el::xstring(v)->sv() == s; }
[[nodiscard]] Value name_of(Value symbol) { return el::xsymbol(symbol)->name; }

/// The names pattern `p` binds.
void pattern_names(Value p, std::vector<Value>& out) {
    switch (head(p)) {
        case T::id: out.push_back(nth(p, 1)); break;
        case T::pdef: case T::prest: pattern_names(nth(p, 1), out); break;
        case T::parr: each(nth(p, 1), [&](Value x) { pattern_names(x, out); }); break;
        case T::pobj:
            each(nth(p, 1), [&](Value x) { pattern_names(nth(x, 1), out); });
            pattern_names(nth(p, 2), out);
            break;
        default: break;
    }
}
[[nodiscard]] std::vector<Value> names_in(Value p) {
    std::vector<Value> v;
    pattern_names(p, v);
    return v;
}

/// Names in the order they came, each with a yes or no.
class NameMap {
  public:
    [[nodiscard]] int find(Value k) const {
        if (index_.empty()) {
            for (std::size_t i = 0; i < all_.size(); ++i)
                if (all_[i].first == k) return static_cast<int>(i);
            return -1;
        }
        const auto it = index_.find(k.bits);
        return it == index_.end() ? -1 : it->second;
    }
    void set(Value k, bool v) {
        if (const int i = find(k); i >= 0) {
            all_[static_cast<std::size_t>(i)].second = v;
            return;
        }
        all_.emplace_back(k, v);
        if (!index_.empty()) index_.emplace(k.bits, static_cast<int>(all_.size()) - 1);
        else if (all_.size() > 12)
            for (std::size_t i = 0; i < all_.size(); ++i) index_.emplace(all_[i].first.bits, static_cast<int>(i));
    }
    [[nodiscard]] bool has(Value k) const {
        const int i = find(k);
        return i >= 0 && all_[static_cast<std::size_t>(i)].second;
    }
    [[nodiscard]] const std::vector<std::pair<Value, bool>>& all() const { return all_; }

  private:
    std::vector<std::pair<Value, bool>>    all_;
    std::unordered_map<std::uint64_t, int> index_;
};

struct Flags {
    bool arrow = false, async = false, gen = false, method = false, fields = false, declared = false, placed = false;
    Value cls = Qnil;
    std::int64_t beg = 0, end = 0;
};
/// What is found out about a function's tree.
struct Info {
    Flags   flags;
    NameMap free, inner, assigned;   // used here or inside and declared nowhere in it; used by functions inside; assigned
    bool    arguments = false, nt = false, this_ = false, home = false;   // used itself, or by a function inside that sees its own
    bool    strict = false;
};
struct ClassParts { Value ctor = Qnil, fields = Qnil; std::vector<Value> members, all; };

struct Capture { Value name; bool box = false, fixed = false; };
struct Later { Value f = Qnil, name = Qnil, meta = Qnil; std::vector<Capture> captures; };

/// A script: its tree, and what is known of the functions in it that were not
/// called yet, which are compiled when they are.
struct Script final : el::NativeObj {
    Value tree = Qnil, source = Qnil, url = Qnil, imports = Qnil;
    std::vector<Value> made;   // trees put together here
    std::unordered_map<std::uint64_t, std::unique_ptr<Info>> infos;
    std::unordered_map<std::uint64_t, ClassParts> classes;
    std::vector<Later> later;

    void trace(el::Tracer& t) override {
        for (const Value v : {tree, source, url, imports}) t.mark(v);
        t.mark_range(made.data(), made.size());
        for (const Later& l : later) {
            t.mark(l.f);
            t.mark(l.name);
            t.mark(l.meta);
        }
    }
};

[[noreturn]] void fail(std::string what) { throw JsSyntax{std::move(what), 0}; }

// ── what a function uses ────────────────────────────────────────────────

[[nodiscard]] bool strict_p(Value body) {
    const Value s = nth(body, 0);
    return head(s) == T::expr && head(nth(s, 1)) == T::str && is_text(nth(nth(s, 1), 1), "use strict");
}
/// The names `var' declares anywhere in `body' (not in functions inside).
[[nodiscard]] std::vector<Value> vars_of(Value body) {
    std::vector<std::vector<Value>> groups;
    const auto walk = [&](const auto& self, Value s) -> void {
        switch (head(s)) {
            case T::var:
                if (nth(s, 1) == W().var) each(nth(s, 2), [&](Value d) { groups.push_back(names_in(nth(d, 0))); });
                break;
            case T::forof: case T::forin:
                if (nth(s, 1) == W().var) groups.push_back(names_in(nth(s, 2)));
                self(self, nth(s, 4));
                break;
            case T::if_: self(self, nth(s, 2)); self(self, nth(s, 3)); break;
            case T::for_: self(self, nth(s, 1)); self(self, nth(s, 4)); break;
            case T::while_: self(self, nth(s, 2)); break;
            case T::dowhile: self(self, nth(s, 1)); break;
            case T::label: case T::with: case T::export_: self(self, nth(s, 2)); break;
            case T::try_: self(self, nth(s, 1)); self(self, nth(s, 3)); self(self, nth(s, 4)); break;
            case T::switch_: each(nth(s, 2), [&](Value c) { each(el::XCDR(c), [&](Value x) { self(self, x); }); }); break;
            case T::block: each(el::XCDR(s), [&](Value x) { self(self, x); }); break;
            default: break;
        }
    };
    each(body, [&](Value s) { walk(walk, s); });
    NameMap seen;
    for (std::size_t i = groups.size(); i-- > 0;)
        for (const Value n : groups[i]) seen.set(n, true);
    std::vector<Value> out;
    for (const auto& [n, _] : seen.all()) out.push_back(n);
    return out;
}
/// What `body' declares for its block, the last first: (name, is it const?).
[[nodiscard]] std::vector<std::pair<Value, bool>> lexicals_of(Value body) {
    std::vector<std::pair<Value, bool>> v;
    each(body, [&](Value s) {
        if (head(s) == T::export_) s = nth(s, 2);
        switch (head(s)) {
            case T::var:
                if (const Value k = nth(s, 1); k == W().let || k == W().const_)
                    each(nth(s, 2), [&](Value d) {
                        for (const Value n : names_in(nth(d, 0))) v.emplace_back(n, k == W().const_);
                    });
                break;
            case T::fdecl: {
                const Value n = nth(nth(s, 1), 1);
                if (std::ranges::find(v, n, &std::pair<Value, bool>::first) == v.end()) v.emplace_back(n, false);
                break;
            }
            case T::cdecl: v.emplace_back(nth(nth(s, 1), 1), false); break;
            case T::exportdefault:
                if (const Value e = nth(s, 1); (head(e) == T::func || head(e) == T::class_) && !el::nilp(nth(e, 1))) v.emplace_back(nth(e, 1), false);
                break;
            default: break;
        }
    });
    std::ranges::reverse(v);
    return v;
}

class Scanner {
  public:
    explicit Scanner(Script& s) : s_(s) {}

    Info& info(Value f, bool strict = false) {
        if (const auto it = s_.infos.find(f.bits); it != s_.infos.end()) return *it->second;
        auto made = std::make_unique<Info>();
        Info& i = *made;
        s_.infos.emplace(f.bits, std::move(made));
        const Words& w = W();
        const Value body = nth(f, 3), params = nth(f, 2), p = nth(f, 4);
        const auto on = [&](Value k) { return !el::nilp(plist(p, k)); };
        i.flags = {on(w.k_arrow), on(w.k_async), on(w.k_gen), on(w.k_method), on(w.k_fields), on(w.k_declared), false, plist(p, w.k_class), 0, 0};
        if (const Value b = plist(p, w.k_beg), e = plist(p, w.k_end); el::fixnump(b) && el::fixnump(e)) {
            i.flags.placed = true;
            i.flags.beg = el::xfixnum(b);
            i.flags.end = el::xfixnum(e);
        }
        i.strict = strict || strict_p(body);
        NameMap all;
        each(params, [&](Value x) { scan(x, i, all); });
        each(body, [&](Value x) { scan(x, i, all); });
        if (i.flags.cls == w.class_ && i.flags.fields) all.set(w.fields, true);
        for (std::size_t k = withs_.size(); k-- > 0;) all.set(withs_[k], true);
        i.arguments = all.has(w.arguments);
        i.nt = all.has(w.nt);
        i.this_ = all.has(w.this_);
        i.home = all.has(w.home);
        // what it declares itself isn't free
        each(params, [&](Value x) {
            for (const Value n : names_in(x)) all.set(n, false);
        });
        for (const Value n : vars_of(body)) all.set(n, false);
        for (const auto& [n, _] : lexicals_of(body)) all.set(n, false);
        if (!i.flags.arrow)
            for (const Value n : {w.this_, w.arguments, w.nt}) all.set(n, false);
        for (const auto& [n, used] : all.all())
            if (used) i.free.set(n, true);
        return i;
    }

    void scan(Value x, Info& i, NameMap& all) {
        if (!el::consp(x)) return;
        const Words& w = W();
        const auto go = [&](Value y) { scan(y, i, all); };
        const auto target = [&](Value p) {
            go(p);
            for (const Value n : names_in(p)) i.assigned.set(n, true);
        };
        switch (head(x)) {
            case T::id: all.set(nth(x, 1), true); return;
            case T::num: case T::str: case T::regex: case T::bigint: case T::null: case T::true_: case T::false_: case T::empty: case T::break_: case T::continue_: case T::privname:
            case T::importmeta: case T::import: case T::exportfrom:
                return;
            case T::this_: all.set(w.this_, true); return;
            case T::newtarget: all.set(w.nt, true); return;
            case T::super:
                all.set(w.home, true);
                all.set(w.this_, true);
                return;
            case T::call:
                if (head(nth(x, 1)) == T::super) {
                    for (const Value n : {w.fn, w.nt, w.fields, w.this_}) all.set(n, true);
                    i.assigned.set(w.this_, true);
                } else go(nth(x, 1));
                each(nth(x, 2), go);
                return;
            case T::func: {
                const Info& in = info(x, i.strict);
                for (const auto& [n, _] : in.free.all()) {
                    i.inner.set(n, true);
                    all.set(n, true);
                }
                for (const auto& [n, _] : in.assigned.all()) i.assigned.set(n, true);
                return;
            }
            case T::fdecl: case T::cdecl: case T::priv: go(nth(x, 1)); return;
            case T::class_:
                go(nth(x, 2));
                for (const Value f : class_parts(x).all) {   // (all of a class is strict)
                    if (head(f) == T::func) (void)info(f, true);
                    go(f);
                }
                for (const Value n : {w.fn, w.home, w.fields}) all.set(n, false);
                if (const Value n = nth(x, 1); !el::nilp(n)) all.set(n, all.has(n));
                return;
            case T::assign: target(nth(x, 2)); go(nth(x, 3)); return;
            case T::update: target(nth(x, 3)); return;
            case T::var: each(nth(x, 2), [&](Value d) { target_first(d, i, all); }); return;
            case T::forof: case T::forin: target(nth(x, 2)); go(nth(x, 3)); go(nth(x, 4)); return;
            case T::try_: for (int k = 1; k < 5; ++k) go(nth(x, k)); return;
            case T::object:
                each(nth(x, 1), [&](Value p) {
                    const T h = head(p);
                    if (h == T::spread) go(nth(p, 1));
                    else if (h == T::cover) go(nth(p, 2));
                    else {
                        if (head(nth(p, 1)) == T::computed) go(nth(nth(p, 1), 1));
                        go(nth(p, 2));
                    }
                });
                return;
            case T::pobj:
                each(nth(x, 1), [&](Value p) {
                    if (head(nth(p, 0)) == T::computed) go(nth(nth(p, 0), 1));
                    go(nth(p, 1));
                });
                go(nth(x, 2));
                return;
            case T::switch_:
                go(nth(x, 1));
                each(nth(x, 2), [&](Value c) {
                    go(nth(c, 0));
                    each(el::XCDR(c), go);
                });
                return;
            case T::label: case T::hasprivate: go(nth(x, 2)); return;
            case T::with:
                go(nth(x, 1));
                withs_.push_back(nth(x, 3));
                go(nth(x, 2));
                withs_.pop_back();
                return;
            case T::tmpl: each(nth(x, 3), go); return;
            case T::tagged: go(nth(x, 1)); each(nth(x, 4), go); return;
            case T::export_:
                go(nth(x, 2));
                each(nth(x, 1), [&](Value n) {
                    const Value s = el::intern(el::xstring(nth(n, 0))->sv());
                    i.inner.set(s, true);
                    i.assigned.set(s, true);
                });
                return;
            default:
                each(el::XCDR(x), [&](Value e) {
                    if (!el::consp(e)) return;
                    if (el::consp(el::XCAR(e))) each(e, go);
                    else go(e);
                });
        }
    }

    /// Class `c`'s constructor, its fields as a function, its members: made once.
    ClassParts& class_parts(Value c) {
        if (const auto it = s_.classes.find(c.bits); it != s_.classes.end()) return it->second;
        const Words& w = W();
        ClassParts p;
        Value ctor = Qnil;
        std::vector<Value> fields;
        const auto method = [&](Value body) { return el::list({sym(T::func), Qnil, Qnil, body, el::list2(w.k_method, Qt)}); };
        each(nth(c, 3), [&](Value m) {
            const bool stat = !el::nilp(nth(m, 1));
            const Value k = nth(m, 2), f = nth(m, 3);
            if (head(m) == T::method && !stat && head(k) == T::str && is_text(nth(k, 1), "constructor")) ctor = f;
            else if (head(m) == T::field) {
                const Value d = el::list3(sym(T::deffield), k, f);
                if (stat) p.members.push_back(el::list2(sym(T::static_), method(el::list1(d))));
                else fields.push_back(d);
            } else if (head(m) == T::block) p.members.push_back(el::list2(sym(T::static_), f));
            else p.members.push_back(m);
        });
        const bool derived = !el::nilp(nth(c, 2));
        if (el::nilp(ctor) && derived) {
            const Value args = el::list2(sym(T::id), w.args);
            ctor = el::list({sym(T::func), Qnil, el::list1(el::list2(sym(T::prest), args)),
                             el::list1(el::list2(sym(T::expr), el::list({sym(T::call), el::list1(sym(T::super)), el::list1(el::list2(sym(T::spread), args)), Qnil}))), Qnil});
        }
        const Value at = nth(c, 4);
        p.ctor = el::list({sym(T::func), nth(c, 1), nth(ctor, 2), nth(ctor, 3),
                           el::list({w.k_declared, Qt, w.k_method, Qt, w.k_class, derived ? w.derived : w.class_, w.k_fields, el::boolv(!fields.empty()), w.k_beg,
                                     el::consp(at) ? el::XCAR(at) : Qnil, w.k_end, el::consp(at) ? el::XCDR(at) : Qnil})});
        s_.made.push_back(p.ctor);
        p.all.push_back(p.ctor);
        if (!fields.empty()) {
            Value l = Qnil;
            for (std::size_t i = fields.size(); i-- > 0;) l = el::cons(fields[i], l);
            p.fields = method(l);
            s_.made.push_back(p.fields);
            p.all.push_back(p.fields);
        }
        for (const Value m : p.members) {
            s_.made.push_back(m);
            p.all.push_back(nth(m, head(m) == T::static_ ? 1 : 3));
        }
        each(nth(c, 3), [&](Value m) {
            if (head(nth(m, 2)) == T::computed) p.all.push_back(nth(nth(m, 2), 1));
        });
        return s_.classes.emplace(c.bits, std::move(p)).first->second;
    }

  private:
    Script&            s_;
    std::vector<Value> withs_;   // the `with' objects around what is looked at

    void target_first(Value d, Info& i, NameMap& all) {
        scan(nth(d, 0), i, all);
        scan(nth(d, 1), i, all);
        for (const Value n : names_in(nth(d, 0))) i.assigned.set(n, true);
    }
};

// ── a function being compiled ───────────────────────────────────────────

struct Var { Value name = Qnil; int slot = -1; bool box = false, fixed = false; Value fn = Qnil; };
struct Scope {
    std::vector<Var> vars;
    std::unordered_map<std::uint64_t, std::size_t> index;   // once there are many
    Value with = Qnil;

    void add(Var v) {
        const std::uint64_t k = v.name.bits;
        vars.push_back(std::move(v));
        if (!index.empty()) index[k] = vars.size() - 1;
        else if (vars.size() > 24)
            for (std::size_t i = 0; i < vars.size(); ++i) index[vars[i].name.bits] = i;
    }
    [[nodiscard]] const Var* find(Value name) const {
        if (!index.empty()) {
            const auto it = index.find(name.bits);
            return it == index.end() ? nullptr : &vars[it->second];
        }
        for (std::size_t i = vars.size(); i-- > 0;)
            if (vars[i].name == name) return &vars[i];
        return nullptr;
    }
};
struct Control {
    enum Kind : std::uint8_t { try_, finally, loop, switch_, label, dispatch } kind{};
    int   end = -1, next = -1, depth = 0, iter = -1;   // labels to go to, and how deep the stack is there
    Value labels = Qnil, last = Qnil;
    std::size_t scopes = 0;
};
struct Fn {
    std::vector<std::uint8_t> code;
    int depth = 0, max = 0;
    std::vector<std::pair<int, Host>> hosted;   // what the machine is to do with what is being pushed from this deep on
    int const_from = -1, const_to = -1, const_index = -1, label_at = -1;   // the last constant pushed: its bytes; the last place a jump comes to
    std::vector<Value> consts;
    std::unordered_map<std::uint64_t, int> table, floats;
    std::vector<Scope> scopes;
    std::vector<Control> ctl;
    Scope captures;
    Info* info = nullptr;
    std::vector<std::pair<int, int>> resumes;   // (number, label)
    std::vector<int> labels;                    // where each is
    std::vector<std::pair<int, int>> fixups;    // (place, label)
    int  gen = 0;                               // 1: a generator or async, 2: both
    Value source = Qnil;
    bool strict = false, withs = false;
};

[[nodiscard]] Value key_symbol(std::string_view name) {
    const Value s = el::intern(name);
    if (!el::nilp(s) && s != Qt && !(!name.empty() && name[0] == ':')) return s;
    Value args[] = {el::make_string_auto(name), el::symbol_value(W().obarray)};
    return el::funcall(W().intern_, args, 2);
}
/// `s` as an array's index, or -1.
[[nodiscard]] std::int64_t index_of(std::string_view s) {
    if (s.empty() || s.size() > 9 || (s[0] == '0' && s.size() > 1)) return -1;
    std::int64_t n = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return -1;
        n = n * 10 + (c - '0');
    }
    return n;
}
[[nodiscard]] bool named_p(Value k) { return head(k) == T::str && index_of(el::xstring(nth(k, 1))->sv()) < 0; }
[[nodiscard]] Value printed(Value v) {
    if (el::symbolp(v)) return name_of(v);
    if (el::stringp(v)) return v;
    Value args[] = {el::make_string("%s", false), v};
    return el::funcall(W().format, args, 2);
}
[[nodiscard]] bool super_p(Value e) { return head(e) == T::super; }
[[nodiscard]] bool id_undefined(Value e) { return head(e) == T::id && nth(e, 1) == W().undefined; }
[[nodiscard]] bool void_zero(Value e) { return head(e) == T::unary && nth(e, 1) == W().void_ && head(nth(e, 2)) == T::num && nth(nth(e, 2), 1) == el::make_fixnum(0); }

class Compiler {
  public:
    explicit Compiler(Script& s, Value box) : s_(s), box_(box), scan_(s) {}

    [[nodiscard]] Value program() {
        const Words& w = W();
        Info top;
        top.strict = strict_p(s_.tree);
        const auto vars = vars_of(s_.tree);
        const auto lexicals = lexicals_of(s_.tree);
        NameMap all;
        each(s_.tree, [&](Value s) { scan_.scan(s, top, all); });
        Fn fn;
        fn.info = &top;
        fn.strict = top.strict;
        fn.scopes.emplace_back();
        f_ = &fn;
        deep(1);
        fn.scopes.back().add({w.this_, 0});
        NameMap functions;
        each(s_.tree, [&](Value s) {
            if (head(s) == T::fdecl) functions.set(nth(nth(s, 1), 1), true);
        });
        // what a script declares is everyone's
        const auto declare = [&](Value n, bool lexical) {
            konst(lexical && !functions.has(n) ? w.f_declare_lexical : w.f_declare_var);
            konst(key_symbol(el::symbol_name(n)));
            call(1);
            drop(1);
        };
        for (const Value n : vars) declare(n, false);
        for (const auto& [n, _] : lexicals) declare(n, true);
        Value last = Qnil;
        each(s_.tree, [&](Value s) {
            last = s;
            if (head(s) != T::fdecl) return;
            closure(nth(s, 1), Qnil);
            set_var(nth(nth(s, 1), 1), true);
        });
        // its value is its last expression's (what eval gives)
        each(s_.tree, [&](Value s) {
            if (s == last && head(s) == T::expr) {
                expr(nth(s, 1));
                op(135, -1);
            } else statement(s);
        });
        konst(Qnil);
        op(135, -1);
        const Value m = blank_meta();
        items(m)[1] = W().empty_name;
        return assemble(257, m);
    }

    /// The module: an async function (THIS EXPORT), EXPORT called with its names and their boxes first.
    [[nodiscard]] Value module() {
        const Words& w = W();
        Value exports = Qnil;
        each(s_.tree, [&](Value s) {
            if (head(s) == T::export_) each(nth(s, 1), [&](Value n) { exports = el::cons(el::list2(nth(n, 1), el::intern(el::xstring(nth(n, 0))->sv())), exports); });
            else if (head(s) == T::exportdefault) exports = el::cons(el::list2(w.default_name, w.default_), exports);
        });
        const Value first = el::list3(sym(T::var), w.var, el::list1(el::list2(el::list2(sym(T::id), w.default_), Qnil)));
        const Value second = el::list2(sym(T::expr), el::list2(sym(T::exportboxes), exports));
        const Value f = el::list({sym(T::func), Qnil, el::list1(el::list2(sym(T::id), w.export_)), el::cons(first, el::cons(second, s_.tree)), el::list({w.k_async, Qt, w.k_method, Qt})});
        s_.made.push_back(f);
        Info& i = scan_.info(f, true);
        for (NameMap* m : {&i.inner, &i.assigned}) {
            m->set(w.default_, true);
            each(exports, [&](Value x) { m->set(nth(x, 1), true); });
        }
        return function(f, {}, el::make_string("module", false), Qnil);
    }

    /// Tree `f` compiled: byte-code whose first constants wait for `captures`.
    [[nodiscard]] Value function(Value f, const std::vector<Capture>& captures, Value name, Value known) {
        const Words& w = W();
        Info& i = scan_.info(f);
        const Flags& flags = i.flags;
        const Value params = nth(f, 2), body = nth(f, 3);
        Fn fn;
        fn.info = &i;
        fn.gen = flags.gen && flags.async ? 2 : flags.gen || flags.async ? 1 : 0;
        fn.source = flags.cls;
        fn.strict = i.strict;
        fn.scopes.emplace_back();
        Fn* const outer = std::exchange(f_, &fn);
        const Value labels = std::exchange(labels_, Qnil);
        const auto chain = std::exchange(chain_, {-1, 0});
        const bool soft = std::exchange(soft_, false);

        bool takes_arguments = false;
        each(params, [&](Value p) {
            for (const Value n : names_in(p)) takes_arguments = takes_arguments || n == w.arguments;
        });
        const bool args = !flags.arrow && i.arguments && !takes_arguments;
        const bool rest = args || some(params, [](Value p) { return head(p) == T::prest; });
        const int count = length(params), nargs = args ? 0 : count - (rest ? 1 : 0), base = fn.gen != 0 ? 3 : 0;
        const Value meta = el::nilp(known) ? this->meta(f, name) : known;

        for (std::size_t n = 0; n < captures.size(); ++n) {   // the first constants are the closure's
            const Value cell = el::list2(w.capture, el::make_fixnum(static_cast<std::int64_t>(n)));
            fn.consts.push_back(cell);
            fn.table.emplace(cell.bits, static_cast<int>(n));
            fn.captures.add({captures[n].name, -1, captures[n].box, captures[n].fixed, cell});
            fn.withs = fn.withs || el::symbol_name(captures[n].name).starts_with("%with");
        }
        // the stack as it is called: THIS, the arguments, the rest as a list
        deep(base + (fn.gen != 0 ? 0 : 2 + nargs));
        if (fn.gen != 0) {
            const int l = label();
            fn.resumes.emplace_back(0, l);
            const int d = label();   // a generator starts by going where it left off; where that can be is known at the end
            go(d);
            fn.ctl.assign(1, Control{.kind = Control::dispatch, .end = d});
            at(l);
            for (int k = 0; k < 1 + nargs + (rest ? 1 : 0); ++k) {
                ref(0);
                number(2 + k);
                op(72, -1);
            }
        }
        if (!flags.arrow) {
            if (!i.strict && i.this_) {
                konst(w.f_this);   // (the window when there is none, an object when it is a number or the like)
                ref(base);
                call(1);
                store(base);
            }
            declare(w.this_, false, base);
        }
        if (!el::nilp(items(meta)[9])) {
            konst(w.f_new_target);
            call(0);
            declare(w.nt, false, fn.depth - 1);
        }
        if (args) {
            konst(w.f_arguments);
            ref(1 + base);
            call(1);
            declare(w.arguments, false, fn.depth - 1);
            int k = 0;   // the parameters, out of the list
            each(params, [&](Value p) {
                if (head(p) == T::prest) {
                    konst(w.nthcdr);
                    number(k);
                    ref(1 + base);
                    call(2);
                } else {
                    number(k);
                    ref(1 + base);
                    op(56, -1);
                }
                ++k;
            });
        }
        int k = args ? fn.depth - count : 1 + base;
        std::vector<std::pair<Value, int>> later;
        each(params, [&](Value p) {
            if (head(p) == T::id) declare(nth(p, 1), false, k);
            else if (head(p) == T::pdef && head(nth(p, 1)) == T::id) {
                const int l = label();
                ref(k);
                if_non_nil(l);
                expr(nth(p, 2));
                store(k);
                at(l);
                declare(nth(nth(p, 1), 1), false, k);
            } else later.emplace_back(p, k);
            ++k;
        });
        for (const auto& [p, slot] : later) {
            const bool more = head(p) == T::prest;
            if (more && head(nth(p, 1)) == T::id) {
                konst(w.f_list_array);
                ref(slot);
                call(1);
                store(slot);
                declare(nth(nth(p, 1), 1), false, slot);
                continue;
            }
            for (const Value n : names_in(p)) declare(n);
            if (more) {
                konst(w.f_list_array);
                ref(slot);
                call(1);
                bind(nth(p, 1), true);
            } else {
                ref(slot);
                bind(p, true);
            }
        }
        for (const Value v : vars_of(body))
            if (fn.scopes.back().find(v) == nullptr) declare(v);
        if (flags.cls == w.class_ && flags.fields) {
            get_var(w.fields);
            get_var(w.this_);
            call(1);
            drop(1);
        }
        hoist(body);
        each(body, [&](Value s) { statement(s); });
        leave_with([&] {
            if (flags.cls == w.derived) get_var(w.this_);
            else konst(Qnil);
        });
        if (fn.gen != 0) {
            at(fn.ctl.front().end);
            fn.depth = 3;
            for (std::size_t r = fn.resumes.size(); r-- > 0;) {
                ref(0);
                number(0);
                op(72, -1);
                number(fn.resumes[r].first);
                op(61, -1);
                if_non_nil(fn.resumes[r].second);
            }
            konst(Qnil);
            op(135, -1);
        }
        items(meta)[8] = el::cons(el::make_fixnum(4 + fn.max), el::cons(el::make_fixnum(nargs), el::boolv(rest)));
        const Value out = assemble(fn.gen != 0 ? 771 : 1 | (1 + nargs) << 8 | 128, meta);
        f_ = outer;
        labels_ = labels;
        chain_ = chain;
        soft_ = soft;
        return out;
    }

  private:
    Script&             s_;
    Value               box_;   // the script, as Lisp has it
    Scanner             scan_;
    Fn*                 f_ = nullptr;
    Value               labels_ = Qnil;        // of the statement about to be compiled
    std::pair<int, int> chain_{-1, 0};         // where `?.' goes when there is nothing, and how deep the stack is there
    bool                soft_ = false;         // in `typeof X': an X there isn't is no error

    [[nodiscard]] static Value* items(Value v) { return el::xvector(v)->items(); }
    /// (wjs-meta NAME LENGTH KIND SOURCE BEG END STRICT SIZE NT)
    [[nodiscard]] static Value blank_meta() {
        const Value m = el::make_pvec(el::PVec::Record, 10, Qnil);
        items(m)[0] = W().meta;
        items(m)[2] = el::make_fixnum(0);
        return m;
    }
    [[nodiscard]] Value meta(Value f, Value name) {
        const Words& w = W();
        const Info& i = scan_.info(f);
        const Flags& g = i.flags;
        const Value m = blank_meta();
        items(m)[1] = !el::nilp(name) ? name : !el::nilp(nth(f, 1)) ? name_of(nth(f, 1)) : w.empty_name;
        int n = 0;
        for (Value l = nth(f, 2); el::consp(l) && head(el::XCAR(l)) != T::pdef && head(el::XCAR(l)) != T::prest; l = el::XCDR(l)) ++n;
        items(m)[2] = el::make_fixnum(n);
        items(m)[3] = !el::nilp(g.cls) ? g.cls : g.gen && g.async ? w.asyncgen : g.gen ? w.gen : g.async ? w.async : g.arrow ? w.arrow : g.method ? w.method : Qnil;
        items(m)[4] = s_.source;
        if (g.placed) {
            items(m)[5] = el::make_fixnum(g.beg);
            items(m)[6] = el::make_fixnum(g.end);
        }
        items(m)[7] = el::boolv(i.strict);
        items(m)[9] = el::boolv(!g.arrow && (g.cls == w.derived || i.nt));
        return m;
    }

    // ── byte-code ───────────────────────────────────────────────────────
    void byte(int b) { f_->code.push_back(static_cast<std::uint8_t>(b)); }
    void two(int n) {
        byte(n & 255);
        byte(n >> 8);
    }
    void deep(int d) {
        f_->depth += d;
        f_->max = std::max(f_->max, f_->depth);
    }
    void op(int b, int d) {
        byte(b);
        deep(d);
    }
    /// `b` with its number: in it, or in one or two bytes after.
    void op_n(int b, int n, int d) {
        if (n < 6) byte(b + n);
        else if (n < 256) {
            byte(b + 6);
            byte(n);
        } else {
            byte(b + 7);
            two(n);
        }
        deep(d);
    }
    [[nodiscard]] int constant(Value v) {   // its place among the constants
        const auto next = static_cast<int>(f_->consts.size());
        const auto [it, fresh] = el::floatp(v) ? f_->floats.try_emplace(std::bit_cast<std::uint64_t>(el::xfloat(v)), next) : f_->table.try_emplace(v.bits, next);
        if (fresh) f_->consts.push_back(v);
        return it->second;
    }
    void konst(Value v) {
        const int i = constant(v);
        f_->const_from = static_cast<int>(f_->code.size());
        f_->const_index = i;
        if (i < 64) byte(192 + i);
        else {
            byte(129);
            two(i);
        }
        f_->const_to = static_cast<int>(f_->code.size());
        deep(1);
    }
    void number(std::int64_t n) { konst(el::make_fixnum(n)); }
    /// Push function `f` to call it with what is pushed next -- or, where the machine does what `f` does, nothing: `call` knows.
    void fn(Value f) {
        if (const Host* h = host_of(f)) f_->hosted.emplace_back(f_->depth, *h);
        else konst(f);
    }
    void call(int n) {
        if (f_->hosted.empty() || f_->hosted.back().first != f_->depth - n) return op_n(32, n, -n);
        const Host h = f_->hosted.back().second;
        f_->hosted.pop_back();
        if (h.args != n) fail("A function is called with what it does not take");
        if (h.op == 185) {
            // o.K: K was pushed last, and nothing comes here from elsewhere
            if (f_->const_to == static_cast<int>(f_->code.size()) && f_->label_at <= f_->const_from) {
                f_->code.resize(static_cast<std::size_t>(f_->const_from));
                f_->const_to = -1;
                byte(185);
                two(f_->const_index);
            } else {
                byte(187);
                byte(el::VmHost::GetEl);
            }
            return deep(-1);
        }
        byte(h.op);
        if (h.op != 184) byte(h.which);
        deep(1 - n);
    }
    /// o.K = v, of the two on top; v is left.
    void put_named(Value k) {
        const int i = constant(k);
        byte(186);
        two(i);
        deep(-1);
    }
    void ref(int slot) {
        const int n = f_->depth - 1 - slot;
        if (n == 0) op(137, 1);
        else op_n(0, n, 1);
    }
    void store(int slot) {   // pop into it
        const int n = f_->depth - 1 - slot;
        if (n < 256) {
            byte(178);
            byte(n);
        } else {
            byte(179);
            two(n);
        }
        deep(-1);
    }
    void drop(int n, bool keep = false) {
        for (; n > 127; n -= 127) {
            byte(182);
            byte(keep ? 255 : 127);
            deep(-127);
        }
        if (n == 0) return;
        if (n == 1 && !keep) op(136, -1);
        else {
            byte(182);
            byte(keep ? 128 | n : n);
            deep(-n);
        }
    }
    [[nodiscard]] int label() {
        f_->labels.push_back(-1);
        return static_cast<int>(f_->labels.size()) - 1;
    }
    void at(int l) {
        f_->labels[static_cast<std::size_t>(l)] = static_cast<int>(f_->code.size());
        f_->label_at = static_cast<int>(f_->code.size());
    }
    void jump(int b, int l, int d) {
        byte(b);
        f_->fixups.emplace_back(static_cast<int>(f_->code.size()), l);
        two(0);
        deep(d);
    }
    void go(int l) { jump(130, l, 0); }
    void if_nil(int l) { jump(131, l, -1); }
    void if_non_nil(int l) { jump(132, l, -1); }
    template <class F> void keep_depth(F&& f) {   // it ends in a jump: what follows finds the stack as it was
        const int d = f_->depth;
        f();
        f_->depth = d;
    }

    [[nodiscard]] Value assemble(int arity, Value meta) {
        if (f_->code.size() > 65535) relay();
        auto& c = f_->code;
        for (const auto& [place, l] : f_->fixups) {
            const int to = f_->labels[static_cast<std::size_t>(l)];
            c[static_cast<std::size_t>(place)] = static_cast<std::uint8_t>(to & 255);
            c[static_cast<std::size_t>(place) + 1] = static_cast<std::uint8_t>(to >> 8);
        }
        const Value consts = el::make_vector(static_cast<std::int64_t>(f_->consts.size()), Qnil);
        std::ranges::copy(f_->consts, items(consts));
        const Value out = el::make_closure(5, 0);
        Value* const s = el::xclosure(out)->slots();
        s[0] = el::make_fixnum(arity);
        s[1] = el::make_unibyte_string({reinterpret_cast<const char*>(c.data()), c.size()});
        s[2] = consts;
        s[3] = el::make_fixnum(2 + f_->max);
        s[4] = meta;
        return out;
    }
    /// A jump has two bytes for where it goes: one that goes further goes by way of a `switch' at the start.
    void relay() {
        int size = 3;
        std::vector<int> far;
        std::unordered_map<int, int> to;   // label → its relay's place
        for (int was = -1; was != size;) {
            was = size;
            for (std::size_t k = f_->fixups.size(); k-- > 0;) {
                const int l = f_->fixups[k].second;
                if (f_->labels[static_cast<std::size_t>(l)] > 65535 - size && to.try_emplace(l, 0).second) far.push_back(l);
            }
            size = 3 + 7 * static_cast<int>(far.size());
        }
        if (size > 60000) fail("A function is too long");
        std::vector<std::uint8_t> old = std::exchange(f_->code, {});
        byte(130);
        two(size);
        const auto fresh = [&](Value v) {
            f_->consts.push_back(v);
            return static_cast<int>(f_->consts.size()) - 1;
        };
        const int nothing = fresh(Qnil);
        for (std::size_t k = far.size(); k-- > 0;) {
            const int l = far[k];
            const Value table = el::make_eq_hash_table();
            el::hash_table_put(table, Qnil, el::make_fixnum(size + f_->labels[static_cast<std::size_t>(l)]));
            to[l] = static_cast<int>(f_->code.size());
            byte(129);
            two(nothing);
            byte(129);
            two(fresh(table));
            byte(183);
        }
        f_->code.insert(f_->code.end(), old.begin(), old.end());
        for (std::size_t l = 0; l < f_->labels.size(); ++l) {
            const auto it = to.find(static_cast<int>(l));
            f_->labels[l] = it != to.end() ? it->second : f_->labels[l] + size;
        }
        for (auto& [place, _] : f_->fixups) place += size;
    }

    // ── variables ───────────────────────────────────────────────────────
    [[nodiscard]] const Var* lookup(Value name) const {
        for (std::size_t i = f_->scopes.size(); i-- > 0;)
            if (const Var* v = f_->scopes[i].find(name)) return v;
        return f_->captures.find(name);
    }
    void declare(Value name, bool fixed = false, int param = -1) {
        const Info& i = *f_->info;
        const bool box = i.inner.has(name) && !(param >= 0 && !i.assigned.has(name));
        const Var v{name, param >= 0 ? param : f_->depth, box, fixed};
        if (param >= 0) {
            if (box) {
                ref(param);
                op(67, 0);
                store(param);
            }
        } else {
            konst(Qnil);
            if (box) op(67, 0);
        }
        f_->scopes.back().add(v);
    }
    /// The `with' objects `name` is looked for in before its variable, inmost first.
    [[nodiscard]] std::vector<Value> with_path(Value name) const {
        std::vector<Value> out;
        if (!f_->withs || el::symbol_name(name).starts_with("%")) return out;
        for (std::size_t i = f_->scopes.size(); i-- > 0;) {
            if (f_->scopes[i].find(name) != nullptr) return out;
            if (!el::nilp(f_->scopes[i].with)) out.push_back(f_->scopes[i].with);
        }
        const std::size_t own = out.size();
        for (const Var& v : f_->captures.vars)
            if (el::symbol_name(v.name).starts_with("%with")) out.push_back(v.name);
        std::sort(out.begin() + static_cast<std::ptrdiff_t>(own), out.end(), [](Value a, Value b) { return el::symbol_name(a) > el::symbol_name(b); });
        return out;
    }
    void get_var(Value name) {
        const Words& w = W();
        const auto path = with_path(name);
        if (path.empty()) return get_plain(name);
        const int end = label();
        const Value k = key_symbol(el::symbol_name(name));
        for (const Value o : path) {
            const int next = label();
            konst(w.f_with_p);
            konst(k);
            get_plain(o);
            call(2);
            if_nil(next);
            fn(w.f_get);
            get_plain(o);
            konst(k);
            call(2);
            go(end);
            at(next);
            deep(-1);
        }
        get_plain(name);
        at(end);
    }
    void set_var(Value name, bool init = false) {   // pop into it
        const Words& w = W();
        const auto path = init ? std::vector<Value>{} : with_path(name);
        if (path.empty()) return set_plain(name, init);
        const int end = label(), v = f_->depth - 1;
        const Value k = key_symbol(el::symbol_name(name));
        for (const Value o : path) {
            const int next = label();
            konst(w.f_with_p);
            konst(k);
            get_plain(o);
            call(2);
            if_nil(next);
            keep_depth([&] {
                konst(w.f_put);
                get_plain(o);
                konst(k);
                ref(v);
                call(3);
                drop(2);
                go(end);
            });
            at(next);
        }
        set_plain(name, init);
        at(end);
    }
    void push_place(const Var& v) {
        if (v.slot >= 0) ref(v.slot);
        else konst(v.fn);
    }
    [[nodiscard]] Value imported(Value name) const {
        for (Value l = s_.imports; el::consp(l); l = el::XCDR(l))
            if (nth(el::XCAR(l), 0) == name) return el::XCAR(l);
        return Qnil;
    }
    void get_plain(Value name) {
        const Words& w = W();
        if (const Var* v = lookup(name)) {
            const bool box = v->box;
            push_place(*v);
            if (box) op(64, 0);
        } else if (const Value im = imported(name); !el::nilp(im)) {
            konst(w.f_import_ref);
            konst(nth(im, 1));
            konst(nth(im, 2));
            call(2);
        } else if (name == w.undefined || name == w.nt || name == w.home || name == w.fn || name == w.fields) konst(Qnil);
        else if (name == w.this_) {
            konst(w.f_window);
            call(0);
        } else {
            fn(soft_ ? w.f_global_soft : w.f_global_ref);
            konst(key_symbol(el::symbol_name(name)));
            call(1);
        }
    }
    void set_plain(Value name, bool init) {
        const Words& w = W();
        const Var* const p = lookup(name);
        if (p == nullptr) {
            konst(w.f_global_set);
            konst(key_symbol(el::symbol_name(name)));
            ref(f_->depth - 3);
            call(2);
            drop(2);
            return;
        }
        const Var v = *p;
        if (v.fixed && !init) {
            konst(w.f_throw_error);
            konst(w.type_error);
            konst(el::make_string_auto("Assignment to constant variable '" + std::string(el::symbol_name(name)) + "'"));
            call(2);
            drop(2);
        } else if (v.box) {
            push_place(v);
            ref(f_->depth - 2);
            op(160, -1);
            drop(2);
        } else if (v.slot >= 0) store(v.slot);
        else drop(1);
    }
    template <class F> void scoped(F&& f) {
        const int from = f_->depth;
        f_->scopes.emplace_back();
        f();
        f_->scopes.pop_back();
        drop(f_->depth - from);
    }
    /// Declare what `body` declares, and make its functions.
    void hoist(Value body) {
        const auto l = lexicals_of(body);
        for (std::size_t i = l.size(); i-- > 0;)
            if (f_->scopes.back().find(l[i].first) == nullptr) declare(l[i].first, l[i].second);
        each(body, [&](Value s) {
            if (head(s) == T::export_) s = nth(s, 2);
            const Value f = nth(s, 1);
            if (head(s) == T::fdecl || (head(s) == T::exportdefault && head(f) == T::func && !el::nilp(nth(f, 1)))) {
                closure(f, Qnil);
                set_var(nth(f, 1), true);
            }
        });
    }

    // ── functions ───────────────────────────────────────────────────────
    void function_expr(Value f, Value name) {
        const Value own = nth(f, 1);
        const int d = f_->depth;
        if (el::nilp(own) || !scan_.info(f, f_->strict).free.has(own)) return closure(f, name);
        // its own name is seen only inside it
        f_->scopes.emplace_back();
        f_->scopes.back().add({own, d, true});
        konst(Qnil);
        op(67, 0);
        closure(f, name);
        ref(d);
        ref(d + 1);
        op(160, -1);
        drop(1);
        drop(1, true);
        f_->scopes.pop_back();
    }
    void closure(Value f, Value name) {
        const Words& w = W();
        const Info& i = scan_.info(f, f_->strict);
        std::vector<Capture> captures;
        std::vector<Var> places;
        for (const auto& [n, _] : i.free.all())
            if (const Var* v = lookup(n)) {
                captures.push_back({n, v->box, v->fixed});
                places.push_back(*v);
            }
        const Flags& g = i.flags;
        const bool lazy = g.placed && g.end - g.beg > 25 && !g.gen && !g.async;
        Value proto = Qnil;
        if (lazy) {
            const Value m = meta(f, name);
            const Value how = el::cons(box_, el::make_fixnum(static_cast<std::int64_t>(s_.later.size())));
            s_.later.push_back({f, name, m, std::move(captures)});
            proto = el::make_vector(3, Qnil);   // [HOW META MADE]: MADE, how often a closure of it was made before any was called
            items(proto)[0] = how;
            items(proto)[1] = m;
        } else proto = function(f, captures, name, Qnil);
        konst(lazy ? w.f_lazy : g.gen || g.async ? w.f_generator : w.make_closure);
        konst(proto);
        for (const Var& v : places) push_place(v);
        call(1 + static_cast<int>(places.size()));
    }

    /// Hand out the value on top, and push what is sent back.
    void yield(Value kind) {
        const Words& w = W();
        const int d = f_->depth - 1, n = static_cast<int>(f_->resumes.size()), l = label(), on = label(), thrown = label();
        std::vector<Control> tries;   // the outermost first
        for (const Control& c : f_->ctl)
            if (c.kind == Control::try_) tries.push_back(c);
        const auto keep = [&](auto&& value) {   // FRAME[k] = value
            value();
            op(73, -2);
            drop(1);
        };
        for (int i = 3; i < d; ++i) {
            ref(0);
            number(i - 1);
            keep([&] { ref(i); });
        }
        ref(0);
        number(0);
        keep([&] { number(n); });
        ref(0);
        number(1);
        keep([&] { konst(kind); });
        for (std::size_t k = 0; k < tries.size(); ++k) byte(48);
        op(135, -1);
        f_->resumes.emplace_back(n, l);
        at(l);
        f_->depth = 3;
        std::size_t t = 0;
        for (int i = 3; i < d; ++i) {
            for (; t < tries.size() && tries[t].depth == i; ++t) push_handler(tries[t].end);
            ref(0);
            number(i - 1);
            op(72, -1);
        }
        for (; t < tries.size(); ++t) push_handler(tries[t].end);
        ref(1);
        if_nil(on);
        ref(1);
        konst(w.throw_);
        op(61, -1);
        if_non_nil(thrown);
        keep_depth([&] { leave_with([&] { ref(2); }); });
        at(thrown);
        konst(w.f_throw);
        ref(2);
        call(1);
        drop(1);
        at(on);
        ref(2);
    }
    void push_handler(int l) {
        konst(W().caught);
        jump(49, l, -1);
    }

    // ── leaving ─────────────────────────────────────────────────────────
    /// Undo what is in force down to the first `left` control entries.
    void leave(std::size_t left) {
        const std::vector<Control> all = f_->ctl;
        while (f_->ctl.size() > left) {
            const Control c = f_->ctl.back();
            f_->ctl.pop_back();
            if (c.kind == Control::try_) byte(48);
            else if (c.kind == Control::loop) close_iter(c);
            else if (c.kind == Control::finally) {   // it sees the variables that are around it, not those where it is left
                std::vector<Scope> inner(std::make_move_iterator(f_->scopes.begin() + static_cast<std::ptrdiff_t>(c.scopes)), std::make_move_iterator(f_->scopes.end()));
                f_->scopes.resize(c.scopes);
                statement(c.last);
                std::ranges::move(inner, std::back_inserter(f_->scopes));
            }
        }
        f_->ctl = all;
    }
    void close_iter(const Control& c) {
        if (c.iter < 0) return;
        konst(W().f_iter_close);
        ref(c.iter);
        call(1);
        drop(1);
    }
    template <class F> void leave_with(F&& value) {
        value();
        leave(0);
        if (f_->gen != 0) {
            ref(0);
            number(1);
            konst(W().done);
            op(73, -2);
            drop(1);
            ref(0);
            number(0);
            number(-1);
            op(73, -2);
            drop(1);
        }
        op(135, -1);
    }
    void break_to(bool brk, Value name) {
        std::size_t i = f_->ctl.size();
        for (; i > 0; --i) {
            const Control& c = f_->ctl[i - 1];
            const bool turns = c.kind == Control::loop;
            if (!turns && c.kind != Control::switch_ && c.kind != Control::label) continue;
            if (!el::nilp(name) ? some(c.labels, [&](Value l) { return l == name; }) : turns || (brk && c.kind == Control::switch_)) break;
        }
        if (i == 0) fail(brk ? "Illegal break" : "Illegal continue");
        const Control to = f_->ctl[i - 1];
        keep_depth([&] {
            leave(i);
            if (brk && to.kind == Control::loop) close_iter(to);
            drop(f_->depth - to.depth);
            go(brk ? to.end : to.next);
        });
    }
    template <class F> void with_ctl(Control c, F&& f) {
        f_->ctl.push_back(c);
        f();
        f_->ctl.pop_back();
    }

    // ── statements ──────────────────────────────────────────────────────
    void statement(Value s) {
        const Words& w = W();
        const Value labels = std::exchange(labels_, Qnil);
        const auto loop = [&](int end, int next, int iter = -1) { return Control{.kind = Control::loop, .end = end, .next = next, .depth = f_->depth, .iter = iter, .labels = labels}; };
        switch (head(s)) {
            case T::expr: effect(nth(s, 1)); break;
            case T::var:
                each(nth(s, 2), [&](Value d) {
                    const Value to = nth(d, 0), v = nth(d, 1);
                    if (!el::nilp(v)) {
                        expr(v, head(to) == T::id ? name_of(nth(to, 1)) : Qnil);
                        bind(to, true);
                    } else if (nth(s, 1) != w.var) {
                        konst(Qnil);
                        bind(to, true);
                    }
                });
                break;
            case T::cdecl:
                klass(nth(s, 1), Qnil);
                set_var(nth(nth(s, 1), 1), true);
                break;
            case T::fdecl: case T::empty: case T::import: case T::exportfrom: break;
            case T::return_:
                keep_depth([&] {
                    leave_with([&] {
                        if (el::nilp(nth(s, 1)) && f_->source == w.derived) get_var(w.this_);
                        else if (!el::nilp(nth(s, 1))) expr(nth(s, 1));
                        else konst(Qnil);
                    });
                });
                break;
            case T::if_: {
                const int other = label(), end = label();
                test(nth(s, 1), other, false);
                body(nth(s, 2));
                if (!el::nilp(nth(s, 3))) {
                    go(end);
                    at(other);
                    body(nth(s, 3));
                    at(end);
                } else at(other);
                break;
            }
            case T::block: {
                const Value all = el::XCDR(s);
                const int l = label();
                const auto run = [&] {
                    if (lexicals_of(all).empty()) each(all, [&](Value x) { statement(x); });
                    else
                        scoped([&] {
                            hoist(all);
                            each(all, [&](Value x) { statement(x); });
                        });
                };
                if (el::nilp(labels)) run();
                else {
                    with_ctl({.kind = Control::label, .end = l, .depth = f_->depth, .labels = labels}, run);
                    at(l);
                }
                break;
            }
            case T::for_: for_loop(s, labels); break;
            case T::while_: {
                const int top = label(), end = label();
                at(top);
                test(nth(s, 1), end, false);
                with_ctl(loop(end, top), [&] { body(nth(s, 2)); });
                go(top);
                at(end);
                break;
            }
            case T::dowhile: {
                const int top = label(), next = label(), end = label();
                at(top);
                with_ctl(loop(end, next), [&] { body(nth(s, 1)); });
                at(next);
                test(nth(s, 2), top, true);
                at(end);
                break;
            }
            case T::forof: for_of(s, labels); break;
            case T::forin: for_in(s, labels); break;
            case T::break_: break_to(true, nth(s, 1)); break;
            case T::continue_: break_to(false, nth(s, 1)); break;
            case T::throw_:
                konst(w.f_throw);
                expr(nth(s, 1));
                call(1);
                drop(1);
                break;
            case T::try_: try_catch(s); break;
            case T::switch_: switch_case(s, labels); break;
            case T::with:
                scoped([&] {
                    konst(w.f_to_object);
                    expr(nth(s, 1));
                    call(1);
                    declare(nth(s, 3), true);
                    ref(f_->depth - 2);
                    set_plain(nth(s, 3), true);
                    f_->scopes.back().with = nth(s, 3);
                    const bool was = std::exchange(f_->withs, true);
                    body(nth(s, 2));
                    f_->withs = was;
                });
                break;
            case T::label: {
                const Value inside = nth(s, 2), names = el::cons(nth(s, 1), labels);
                switch (head(inside)) {
                    case T::for_: case T::forof: case T::forin: case T::while_: case T::dowhile: case T::block: case T::switch_: case T::label:
                        labels_ = names;
                        statement(inside);
                        break;
                    default: {
                        const int l = label();
                        with_ctl({.kind = Control::label, .end = l, .depth = f_->depth, .labels = names}, [&] { body(inside); });
                        at(l);
                    }
                }
                break;
            }
            case T::deffield: {
                const Value k = nth(s, 1);
                const T h = head(k);
                konst(h == T::privname ? w.f_define_hidden : w.f_define);
                get_var(w.this_);
                key(k);
                if (!el::nilp(nth(s, 2))) expr(nth(s, 2), h == T::str || h == T::privname ? printed(nth(k, 1)) : Qnil);
                else konst(Qnil);
                call(3);
                drop(1);
                break;
            }
            case T::export_:
                if (!el::nilp(nth(s, 2))) statement(nth(s, 2));
                break;
            case T::exportdefault: {
                const Value e = nth(s, 1);
                const bool named = !el::nilp(nth(e, 1));
                if (head(e) == T::func && named) get_var(nth(e, 1));
                else if (head(e) == T::class_ && named) {
                    klass(e, Qnil);
                    op(137, 1);
                    set_var(nth(e, 1), true);
                } else expr(e, w.default_name);
                set_var(w.default_, true);
                break;
            }
            default: fail("This isn't a statement");
        }
    }
    /// A statement that is another's body: what it declares is its own.
    void body(Value s) { statement(head(s) == T::fdecl || head(s) == T::cdecl ? el::list2(sym(T::block), s) : s); }

    void for_loop(Value s, Value labels) {
        const Words& w = W();
        const Value init = nth(s, 1), when = nth(s, 2), step = nth(s, 3);
        const bool lexical = head(init) == T::var && nth(init, 1) != w.var;
        scoped([&] {
            if (lexical)
                each(nth(init, 2), [&](Value d) {
                    for (const Value n : names_in(nth(d, 0))) declare(n, nth(init, 1) == w.const_);
                });
            if (!el::nilp(init)) statement(init);
            const int top = label(), next = label(), end = label();
            at(top);
            if (!el::nilp(when)) test(when, end, false);
            with_ctl({.kind = Control::loop, .end = end, .next = next, .depth = f_->depth, .labels = labels}, [&] { body(nth(s, 4)); });
            at(next);
            if (lexical) {   // each turn has variables of its own: functions made in this one keep theirs
                const auto& vars = f_->scopes.back().vars;
                for (std::size_t i = vars.size(); i-- > 0;)
                    if (vars[i].box) {
                        ref(vars[i].slot);
                        op(64, 0);
                        op(67, 0);
                        store(vars[i].slot);
                    }
            }
            if (!el::nilp(step)) effect(step);
            go(top);
            at(end);
        });
    }
    void loop_target(Value kind, Value to) {   // pop this turn's value into it
        if (kind == W().let || kind == W().const_) {
            const int v = f_->depth - 1;
            for (const Value n : names_in(to)) declare(n);
            ref(v);
        }
        bind(to, !el::nilp(kind));
    }
    void for_of(Value s, Value labels) {
        const Words& w = W();
        const bool await = !el::nilp(nth(s, 5));
        const int top = label(), end = label(), next = label(), done = label();
        konst(await ? w.f_async_iter : w.f_iter);
        expr(nth(s, 3));
        call(1);
        const int it = f_->depth - 1;
        at(top);
        if (await) {
            konst(w.f_iter_result);
            konst(w.f_async_iter_next);
            ref(it);
            call(1);
            yield(w.await);
        } else {
            konst(w.f_iter_next);
            ref(it);
        }
        call(1);
        op(137, 1);
        konst(w.iter_done);
        op(61, -1);
        if_non_nil(done);
        with_ctl({.kind = Control::loop, .end = end, .next = next, .depth = it + 1, .iter = it, .labels = labels}, [&] {
            f_->scopes.emplace_back();
            loop_target(nth(s, 1), nth(s, 2));
            body(nth(s, 4));
            f_->scopes.pop_back();
            drop(f_->depth - (it + 1));
        });
        at(next);
        go(top);
        at(done);
        deep(1);
        drop(1);
        at(end);
        drop(1);
    }
    void for_in(Value s, Value labels) {
        const int top = label(), end = label(), next = label();
        konst(W().f_for_in_keys);
        expr(nth(s, 3));
        call(1);
        const int l = f_->depth - 1;
        at(top);
        ref(l);
        if_nil(end);
        with_ctl({.kind = Control::loop, .end = end, .next = next, .depth = l + 1, .labels = labels}, [&] {
            f_->scopes.emplace_back();
            ref(l);
            op(64, 0);
            ref(l);
            op(65, 0);
            store(l);
            loop_target(nth(s, 1), nth(s, 2));
            body(nth(s, 4));
            f_->scopes.pop_back();
            drop(f_->depth - (l + 1));
        });
        at(next);
        go(top);
        at(end);
        drop(1);
    }
    void try_catch(Value s) {
        const Words& w = W();
        const Value inside = nth(s, 1), param = nth(s, 2), handler = nth(s, 3), last = nth(s, 4);
        const int end = label();
        const auto caught = [&] {   // the body with its catch
            if (el::nilp(handler)) return statement(inside);
            const int l = label(), after = label(), d = f_->depth;
            push_handler(l);
            with_ctl({.kind = Control::try_, .end = l, .depth = d}, [&] { statement(inside); });
            byte(48);
            go(after);
            at(l);
            deep(1);
            konst(w.f_caught);
            ref(d);
            call(1);
            store(d);
            f_->scopes.emplace_back();
            if (!el::nilp(param)) {
                for (const Value n : names_in(param)) declare(n);
                ref(d);
                bind(param, true);
            }
            statement(handler);
            f_->scopes.pop_back();
            drop(f_->depth - d);
            at(after);
        };
        if (el::nilp(last)) return caught();
        const int l = label(), d = f_->depth;
        push_handler(l);
        with_ctl({.kind = Control::finally, .last = last, .scopes = f_->scopes.size()}, [&] { with_ctl({.kind = Control::try_, .end = l, .depth = d}, caught); });
        byte(48);
        statement(last);
        go(end);
        at(l);
        deep(1);
        statement(last);
        konst(w.f_rethrow);
        ref(d);
        call(1);
        drop(2);
        at(end);
    }
    void switch_case(Value s, Value labels) {
        const int end = label(), d = f_->depth;
        std::vector<std::pair<int, Value>> cases;
        std::vector<Value> all;
        each(nth(s, 2), [&](Value c) {
            cases.emplace_back(label(), c);
            each(el::XCDR(c), [&](Value x) { all.push_back(x); });
        });
        Value statements = Qnil;
        for (std::size_t i = all.size(); i-- > 0;) statements = el::cons(all[i], statements);
        expr(nth(s, 1));
        f_->scopes.emplace_back();
        with_ctl({.kind = Control::switch_, .end = end, .depth = d, .labels = labels}, [&] {
            hoist(statements);
            int other = -1;
            for (const auto& [l, c] : cases) {
                if (el::XCAR(c) == W().default_case) other = l;
                else {
                    same([&] { ref(d); }, el::XCAR(c));
                    if_non_nil(l);
                }
            }
            if (other >= 0) go(other);
            else
                keep_depth([&] {
                    drop(f_->depth - d);
                    go(end);
                });
            for (const auto& [l, c] : cases) {
                at(l);
                each(el::XCDR(c), [&](Value x) { statement(x); });
            }
            f_->scopes.pop_back();
            drop(f_->depth - d);
        });
        at(end);
    }

    // ── binding patterns ────────────────────────────────────────────────
    void bind(Value to, bool init) {   // pop the value on top into it
        const Words& w = W();
        const int v = f_->depth - 1;
        switch (head(to)) {
            case T::id: set_var(nth(to, 1), init); break;
            case T::pdef: {
                const int l = label();
                const Value p = nth(to, 1);
                ref(v);
                if_non_nil(l);
                expr(nth(to, 2), head(p) == T::id ? name_of(nth(p, 1)) : Qnil);
                store(v);
                at(l);
                bind(p, init);
                break;
            }
            case T::member: case T::priv:
                put(to, [&] { ref(v); });
                drop(2);
                break;
            case T::parr:
                konst(w.f_iter);
                ref(v);
                call(1);
                store(v);
                each(nth(to, 1), [&](Value p) {
                    const bool rest = head(p) == T::prest;
                    konst(rest ? w.f_iter_rest : w.f_iter_step);
                    ref(v);
                    call(1);
                    if (rest) bind(nth(p, 1), init);
                    else if (!el::nilp(p)) bind(p, init);
                    else drop(1);
                });
                drop(1);
                break;
            case T::pobj: {
                std::vector<Value> keys;
                konst(w.f_need_object);
                ref(v);
                call(1);
                drop(1);
                each(nth(to, 1), [&](Value p) {
                    const Value k = nth(p, 0);
                    keys.push_back(k);
                    fn(head(k) == T::str ? w.f_get : w.f_get_el);
                    ref(v);
                    key(k);
                    call(2);
                    bind(nth(p, 1), init);
                });
                if (const Value rest = nth(to, 2); !el::nilp(rest)) {
                    konst(w.f_object_rest);
                    ref(v);
                    for (std::size_t i = keys.size(); i-- > 0;) key(keys[i]);
                    call(1 + static_cast<int>(keys.size()));
                    bind(rest, init);
                }
                drop(1);
                break;
            }
            default: fail("Invalid assignment target");
        }
    }
    void key(Value k) {   // push property name K: a symbol when it is known
        switch (head(k)) {
            case T::str: {
                const std::string_view s = el::xstring(nth(k, 1))->sv();
                const std::int64_t i = index_of(s);
                konst(i >= 0 ? el::make_fixnum(i) : key_symbol(s));
                break;
            }
            case T::num: konst(nth(k, 1)); break;
            case T::privname: private_key(nth(k, 1)); break;
            case T::computed: expr(nth(k, 1)); break;
            default: expr(k);
        }
    }
    void private_key(Value n) { konst(el::intern("#" + std::string(el::symbol_name(n)))); }
    /// Assign what `value` pushes to member `to`; it is left on top.
    template <class F> void put(Value to, F&& value) {
        const Words& w = W();
        if (head(to) == T::priv) {
            konst(w.f_put_hidden);
            expr(nth(to, 1));
            private_key(nth(to, 2));
        } else if (super_p(nth(to, 1))) {
            konst(w.f_put_el);
            get_var(w.this_);
            key(nth(to, 2));
        } else if (named_p(nth(to, 2)) && host_of(w.f_get) != nullptr) {
            expr(nth(to, 1));
            value();
            return put_named(key_symbol(el::xstring(nth(nth(to, 2), 1))->sv()));
        } else {
            fn(named_p(nth(to, 2)) ? w.f_put : w.f_put_el);
            expr(nth(to, 1));
            key(nth(to, 2));
        }
        value();
        call(3);
    }

    // ── expressions ─────────────────────────────────────────────────────
    [[nodiscard]] static bool boolean_p(Value e) {
        const Words& w = W();
        const Value o = nth(e, 1);
        switch (head(e)) {
            case T::binary: return !el::nilp(among(w.testing, o)) || o == w.eq3 || o == w.ne3 || o == w.ne;
            case T::unary: return o == w.bang || o == w.delete_;
            case T::true_: case T::false_: case T::hasprivate: return true;
            case T::logical: return (o == w.andand || o == w.oror) && boolean_p(nth(e, 2)) && boolean_p(nth(e, 3));
            default: return false;
        }
    }
    template <class F> void same(F&& a, Value b) {   // push t or nil: is what `a` pushes === expression b?
        const T h = head(b);
        if (h == T::null || h == T::true_ || h == T::false_ || id_undefined(b) || void_zero(b)) {
            a();
            expr(b);
            op(61, -1);
        } else if (h == T::str) {
            a();
            konst(nth(b, 1));
            op(154, -1);
        } else {
            fn(W().f_same);
            a();
            expr(b);
            call(2);
        }
    }
    [[nodiscard]] static bool constant_p(Value e) {
        const T h = head(e);
        return h == T::null || h == T::true_ || h == T::false_ || h == T::str || id_undefined(e) || void_zero(e);
    }
    void is_nothing() {   // is what is on top null or undefined?
        konst(W().nothing);
        op(62, -1);
    }
    /// Push t or nil for boolean expression `e`.
    void condition(Value e) {
        const Words& w = W();
        const T h = head(e);
        const Value o = nth(e, 1);
        if (h == T::true_ || h == T::false_) return konst(el::boolv(h == T::true_));
        if (h == T::unary && o == w.bang) {
            truth(nth(e, 2));
            op(63, 0);
            return;
        }
        if (h == T::unary && o == w.delete_) {
            const Value x = nth(e, 2), m = nth(x, 1);
            if (head(x) == T::member) {
                konst(w.f_delete);
                expr(nth(x, 1));
                key(nth(x, 2));
                call(2);
            } else if (head(x) == T::chain && head(m) == T::member) {   // (where the chain is left early there is nothing to delete: true)
                const int end = label();
                const auto was = std::exchange(chain_, {end, f_->depth});
                konst(w.f_delete);
                expr(nth(m, 1));
                maybe_null(m);
                key(nth(m, 2));
                call(2);
                op(63, 0);
                at(end);
                op(63, 0);
                chain_ = was;
            } else {
                effect(x);
                konst(Qt);
            }
            return;
        }
        if (h == T::hasprivate) {
            konst(w.f_has_own);
            expr(nth(e, 2));
            private_key(o);
            call(2);
            return;
        }
        if (h == T::binary) {
            const Value a = nth(e, 2), b = nth(e, 3);
            if (o == w.eq3 || o == w.ne3) {
                if (constant_p(a) && !constant_p(b)) same([&] { expr(b); }, a);
                else same([&] { expr(a); }, b);
                if (o == w.ne3) op(63, 0);
            } else if (o == w.eq2 || o == w.ne) {
                if (head(b) == T::null || id_undefined(b) || void_zero(b)) {
                    expr(a);
                    is_nothing();
                } else if (head(a) == T::null) {
                    expr(b);
                    is_nothing();
                } else {
                    fn(w.f_equal);
                    expr(a);
                    expr(b);
                    call(2);
                }
                if (o == w.ne) op(63, 0);
            } else {
                fn(among(w.testing, o));
                expr(a);
                expr(b);
                call(2);
            }
            return;
        }
        const int no = label(), end = label();
        test(e, no, false);
        konst(Qt);
        go(end);
        at(no);
        deep(-1);
        konst(Qnil);
        at(end);
    }
    void truth(Value e) {   // push t or nil: is it true?
        if (boolean_p(e)) return condition(e);
        fn(W().f_true);
        expr(e);
        call(1);
    }
    /// Go to `l` if `e` is true (`when`) or false; go on otherwise.
    void test(Value e, int l, bool when) {
        const Words& w = W();
        const T h = head(e);
        const Value o = nth(e, 1);
        if (h == T::unary && o == w.bang) return test(nth(e, 2), l, !when);
        if (h == T::logical && (o == w.andand || o == w.oror)) {
            const Value a = nth(e, 2), b = nth(e, 3);
            if ((o == w.andand) == when) {
                const int other = label();
                test(a, other, !when);
                test(b, l, when);
                at(other);
            } else {
                test(a, l, when);
                test(b, l, when);
            }
            return;
        }
        if (h == T::true_ || h == T::false_) {
            if ((h == T::true_) == when) go(l);
            return;
        }
        truth(e);
        if (when) if_non_nil(l);
        else if_nil(l);
    }
    void effect(Value e) {   // for what it does
        const Words& w = W();
        const Value o = nth(e, 1);
        switch (head(e)) {
            case T::assign:
                if (o == w.eq && head(nth(e, 2)) == T::id) {
                    const Value n = nth(nth(e, 2), 1);
                    expr(nth(e, 3), name_of(n));
                    return set_var(n);
                }
                break;
            case T::update:
                if (head(nth(e, 3)) == T::id) {
                    const Value n = nth(nth(e, 3), 1);
                    step(o, [&] { get_var(n); });
                    return set_var(n);
                }
                break;
            case T::seq: return each(el::XCDR(e), [&](Value x) { effect(x); });
            case T::logical:
                if (o == w.andand || o == w.oror) {
                    const int l = label();
                    test(nth(e, 2), l, o == w.oror);
                    effect(nth(e, 3));
                    return at(l);
                }
                break;
            case T::cond: {
                const int other = label(), end = label();
                test(o, other, false);
                effect(nth(e, 2));
                go(end);
                at(other);
                effect(nth(e, 3));
                return at(end);
            }
            default: break;
        }
        expr(e);
        drop(1);
    }
    template <class F> void step(Value o, F&& value) {   // push it one more or less
        const Words& w = W();
        const int slow = label(), end = label(), d = f_->depth;
        const bool up = o == w.plus2;
        value();
        op(137, 1);
        op(168, 0);   // integerp
        if_nil(slow);
        op(up ? 84 : 83, 0);
        go(end);
        at(slow);
        fn(up ? w.f_inc : w.f_dec);
        ref(d);
        call(1);
        store(d);
        at(end);
    }
    void materialize(Value e) {
        const int no = label(), end = label();
        test(e, no, false);
        konst(Qt);
        go(end);
        at(no);
        deep(-1);
        konst(W().k_false);
        at(end);
    }
    [[nodiscard]] static bool spread_p(Value l) {
        return some(l, [](Value a) { return head(a) == T::spread; });
    }

    /// Push what `e` is. `name`: what a function made here is called.
    void expr(Value e, Value name = Qnil) {
        const Words& w = W();
        const Value a = nth(e, 1);
        switch (head(e)) {
            case T::num: case T::str: konst(a); break;
            case T::id: get_var(a); break;
            case T::this_: get_var(w.this_); break;
            case T::null: konst(w.k_null); break;
            case T::true_: konst(Qt); break;
            case T::false_: konst(w.k_false); break;
            case T::bigint:
                konst(w.cons);
                konst(w.big);
                konst(a);
                call(2);
                break;
            case T::member:
                if (super_p(a)) {
                    konst(w.f_super_get);
                    get_var(w.home);
                    key(nth(e, 2));
                    get_var(w.this_);
                    call(3);
                } else {
                    fn(named_p(nth(e, 2)) ? w.f_get : w.f_get_el);
                    expr(a);
                    maybe_null(e);
                    key(nth(e, 2));
                    call(2);
                }
                break;
            case T::priv:
                fn(w.f_get);
                expr(a);
                maybe_null(e);
                private_key(nth(e, 2));
                call(2);
                break;
            case T::chain: {
                const int end = label();
                const auto was = std::exchange(chain_, {end, f_->depth});
                expr(a);
                chain_ = was;
                at(end);
                break;
            }
            case T::call: call_expr(e); break;
            case T::new_: {
                const Value args = nth(e, 2);
                if (spread_p(args)) {
                    konst(w.apply);
                    konst(w.f_new);
                    expr(a);
                    argument_list(args);
                    call(3);
                } else {
                    konst(w.f_new);
                    expr(a);
                    each(args, [&](Value x) { expr(x); });
                    call(1 + length(args));
                }
                break;
            }
            case T::func: function_expr(e, name); break;
            case T::class_: klass(e, name); break;
            case T::assign: assign(a, nth(e, 2), nth(e, 3)); break;
            case T::update: {
                const bool before = !el::nilp(nth(e, 2));
                const Value to = nth(e, 3);
                if (head(to) == T::id) {
                    const Value n = nth(to, 1);
                    if (before) {
                        step(a, [&] { get_var(n); });
                        op(137, 1);
                    } else {
                        fn(w.f_number);
                        get_var(n);
                        call(1);
                        const int v = f_->depth - 1;
                        step(a, [&] { ref(v); });
                    }
                    set_var(n);
                } else {
                    konst(before ? w.f_step_before : w.f_step_after);
                    expr(nth(to, 1));
                    if (head(to) == T::priv) private_key(nth(to, 2));
                    else key(nth(to, 2));
                    number(a == w.plus2 ? 1 : -1);
                    call(3);
                }
                break;
            }
            case T::unary: {
                const Value x = nth(e, 2);
                if (a == w.typeof_) {
                    const Value n = nth(x, 1);
                    if (head(x) == T::id && !with_path(n).empty()) {
                        fn(w.f_typeof);
                        const bool was = std::exchange(soft_, true);
                        get_var(n);
                        soft_ = was;
                    } else if (head(x) == T::id && lookup(n) == nullptr && el::nilp(imported(n))) {
                        konst(w.f_global_typeof);
                        konst(key_symbol(el::symbol_name(n)));
                    } else {
                        fn(w.f_typeof);
                        expr(x);
                    }
                    call(1);
                } else if (a == w.void_) {
                    effect(x);
                    konst(Qnil);
                } else if (a == w.bang || a == w.delete_) materialize(e);
                else {
                    fn(a == w.minus ? w.f_negate : a == w.plus ? w.f_to_number : w.f_not);
                    expr(x);
                    call(1);
                }
                break;
            }
            case T::binary:
                if (boolean_p(e)) materialize(e);
                else {
                    fn(among(w.arithmetic, a));
                    expr(nth(e, 2));
                    expr(nth(e, 3));
                    call(2);
                }
                break;
            case T::hasprivate: materialize(e); break;
            case T::logical:
                if (boolean_p(e)) materialize(e);
                else {
                    const int end = label(), d = f_->depth;
                    expr(nth(e, 2));
                    stop_unless(a == w.quest2 ? 0 : a == w.andand ? 1 : 2, d, end);
                    drop(1);
                    expr(nth(e, 3));
                    at(end);
                }
                break;
            case T::cond: {
                const int other = label(), end = label();
                test(a, other, false);
                expr(nth(e, 2), name);
                go(end);
                at(other);
                deep(-1);
                expr(nth(e, 3), name);
                at(end);
                break;
            }
            case T::seq: {
                Value l = el::XCDR(e);
                for (; el::consp(el::XCDR(l)); l = el::XCDR(l)) effect(el::XCAR(l));
                expr(el::XCAR(l));
                break;
            }
            case T::array:
                if (data_p(e)) literal(e);
                else if (spread_p(a)) {
                    konst(w.f_list_array);
                    argument_list(a);
                    call(1);
                } else {
                    konst(w.f_array);
                    each(a, [&](Value x) { el::nilp(x) ? konst(Qnil) : expr(x); });
                    call(length(a));
                }
                break;
            case T::object: data_p(e) ? literal(e) : object(a); break;
            case T::tmpl: {
                konst(w.f_template);
                int n = 0;
                Value xs = nth(e, 3);
                each(a, [&](Value s) {
                    konst(s);
                    ++n;
                    if (!el::consp(xs)) return;
                    expr(el::XCAR(xs));
                    xs = el::XCDR(xs);
                    ++n;
                });
                call(n);
                break;
            }
            case T::tagged:
                callee(a);
                konst(w.f_template_object);
                konst(el::list2(nth(e, 2), nth(e, 3)));
                call(1);
                each(nth(e, 4), [&](Value x) { expr(x); });
                call(2 + length(nth(e, 4)));
                after_callee(a);
                break;
            case T::regex:
                konst(w.f_regexp);
                konst(a);
                konst(nth(e, 2));
                call(2);
                break;
            case T::yield:
                if (!el::nilp(nth(e, 2))) yield_star(a);
                else {
                    if (!el::nilp(a)) expr(a);
                    else konst(Qnil);
                    if (f_->gen == 2) yield(w.await);
                    yield(w.yield);
                }
                break;
            case T::await:
                expr(a);
                if (f_->gen == 0) fail("`await' outside an async function");
                yield(w.await);
                break;
            case T::newtarget: get_var(w.nt); break;
            case T::importcall:
                konst(w.f_import);
                expr(a);
                konst(s_.url);
                call(2);
                break;
            case T::importmeta:
                konst(w.f_import_meta);
                konst(s_.url);
                call(1);
                break;
            case T::exportboxes: {
                get_var(w.export_);
                konst(Qnil);
                int n = 0;
                each(a, [&](Value x) {
                    const Var* const v = lookup(nth(x, 1));
                    const bool box = v != nullptr && v->box;
                    const int slot = box ? v->slot : 0;
                    konst(w.cons);
                    konst(nth(x, 0));
                    if (box) ref(slot);
                    else {
                        const Value im = imported(nth(x, 1));
                        konst(el::nilp(im) ? el::list1(Qnil) : im);
                    }
                    call(2);
                    ++n;
                });
                call(1 + n);
                break;
            }
            case T::spread: fail("Unexpected ...");
            default: fail("Unexpected token");
        }
    }
    /// The value at `d` is on top: go to `end` with it unless it is nothing (0), true (1), false (2).
    void stop_unless(int what, int d, int end) {
        if (what == 0) {
            ref(d);
            is_nothing();
            return if_nil(end);
        }
        fn(W().f_true);
        ref(d);
        call(1);
        if (what == 1) if_nil(end);
        else if_non_nil(end);
    }
    void leave_chain() {
        keep_depth([&] {
            drop(f_->depth - chain_.second);
            konst(Qnil);
            go(chain_.first);
        });
    }
    /// `e` may be `?.': leave the chain if what is on top is nothing.
    void maybe_null(Value e) {
        if (el::nilp(nth(e, 3))) return;
        const int on = label();
        op(137, 1);
        is_nothing();
        if_nil(on);
        leave_chain();
        at(on);
    }
    void yield_star(Value e) {   // what its iterator gives, one after another
        const Words& w = W();
        konst(w.f_iter);
        expr(e);
        call(1);
        const int it = f_->depth - 1, top = label(), end = label();
        at(top);
        konst(w.f_iter_next);
        ref(it);
        call(1);
        op(137, 1);
        konst(w.iter_done);
        op(61, -1);
        if_non_nil(end);
        yield(w.yield);
        drop(1);
        go(top);
        at(end);
        deep(1);
        drop(1);
        konst(w.f_iter_value);
        ref(it);
        call(1);
        store(it);
    }
    void argument_list(Value all) {   // push the values as a list, the spread ones spread
        const Words& w = W();
        int n = 0, run = 0;
        konst(w.append);
        const auto flush = [&] {
            if (run == 0) return;
            byte(175);
            byte(run);
            deep(1 - run);
            ++n;
            run = 0;
        };
        each(all, [&](Value a) {
            if (head(a) == T::spread) {
                flush();
                konst(w.f_spread);
                expr(nth(a, 1));
                call(1);
                ++n;
            } else {
                if (el::nilp(a)) konst(Qnil);
                else expr(a);
                if (++run == 200) flush();
            }
        });
        flush();
        konst(Qnil);
        call(1 + n);
    }
    /// Push function `f` and its `this'; for a member, over the object itself.
    void callee(Value f) {
        const Words& w = W();
        const T h = head(f);
        if (h == T::member && super_p(nth(f, 1))) {
            expr(f);
            get_var(w.this_);
        } else if (h == T::member || h == T::priv) {
            expr(nth(f, 1));
            const int o = f_->depth - 1;
            maybe_null(f);
            fn(h == T::priv || named_p(nth(f, 2)) ? w.f_get_method : w.f_get_method_el);
            ref(o);
            if (h == T::priv) private_key(nth(f, 2));
            else key(nth(f, 2));
            call(2);
            ref(o);
        } else {
            expr(f);
            konst(Qnil);
        }
    }
    void after_callee(Value f) {
        if ((head(f) == T::member || head(f) == T::priv) && !super_p(nth(f, 1))) drop(1, true);
    }
    void optional_call() {   // [F THIS] on the stack: leave the chain if F is nothing
        const int on = label();
        ref(f_->depth - 2);
        is_nothing();
        if_nil(on);
        leave_chain();
        at(on);
    }
    void call_expr(Value e) {
        const Words& w = W();
        const Value f = nth(e, 1), args = nth(e, 2);
        const bool optional = !el::nilp(nth(e, 3));
        if (super_p(f)) {
            konst(w.f_super_call);
            get_var(w.fn);
            get_var(w.nt);
            argument_list(args);
            call(3);
            op(137, 1);
            set_var(w.this_);
            if (lookup(w.fields) != nullptr) {
                konst(w.f_init_fields);
                get_var(w.fields);
                get_var(w.this_);
                call(2);
                drop(1);
            }
        } else if (spread_p(args)) {
            const int d = f_->depth;
            callee(f);
            if (optional) optional_call();
            const int self = f_->depth - 1;
            konst(w.apply);
            ref(self - 1);
            ref(self);
            argument_list(args);
            call(3);
            drop(f_->depth - d - 1, true);
        } else {
            callee(f);
            if (optional) optional_call();
            each(args, [&](Value a) { expr(a); });
            call(1 + length(args));
            after_callee(f);
        }
    }
    void assign(Value o, Value to, Value v) {
        const Words& w = W();
        const T h = head(to);
        if (o == w.eq) {
            if (h == T::id) {
                expr(v, name_of(nth(to, 1)));
                op(137, 1);
                set_var(nth(to, 1));
            } else if (h == T::member || h == T::priv) put(to, [&] { expr(v); });
            else {
                expr(v);
                op(137, 1);
                bind(to, false);
            }
            return;
        }
        if (o == w.both_eq || o == w.either_eq || o == w.quest_eq) {
            const int end = label(), d = f_->depth;
            expr(to);
            stop_unless(o == w.quest_eq ? 0 : o == w.both_eq ? 1 : 2, d, end);
            drop(1);
            assign(w.eq, to, v);
            return at(end);
        }
        const Value f = among(w.assigning, o);
        if (h == T::id) {
            fn(f);
            get_var(nth(to, 1));
            expr(v);
            call(2);
            op(137, 1);
            return set_var(nth(to, 1));
        }
        fn(h == T::priv ? w.f_put_hidden : w.f_put_el);
        if (super_p(nth(to, 1))) get_var(w.this_);
        else expr(nth(to, 1));
        if (h == T::priv) private_key(nth(to, 2));
        else key(nth(to, 2));
        const int d = f_->depth;
        fn(f);
        fn(w.f_get_el);
        ref(d - 2);
        ref(d - 1);
        call(2);
        expr(v);
        call(2);
        call(3);
    }

    /// Is `e` a big literal of nothing but data? Its tree is kept then, instead of code that makes it.
    [[nodiscard]] static bool data_p(Value e) {
        const Value all = nth(e, 1);
        if (!el::consp(all) || el::nilp(el::XCDR(all))) return false;
        int n = 0;
        const auto plain = [&](const auto& self, Value x) -> bool {
            ++n;
            if (el::nilp(x)) return true;
            switch (head(x)) {
                case T::num: case T::str: case T::null: case T::true_: case T::false_: return true;
                case T::id: return id_undefined(x);
                case T::array: return !some(nth(x, 1), [&](Value y) { return !self(self, y); });
                case T::object:
                    return !some(nth(x, 1), [&](Value p) {
                        const Value k = nth(p, 1);
                        return head(p) != T::prop || (head(k) != T::str && head(k) != T::num) || (head(k) == T::str && is_text(nth(k, 1), "__proto__")) || !self(self, nth(p, 2));
                    });
                default: return false;
            }
        };
        return plain(plain, e) && n > 24;
    }
    void literal(Value e) {
        konst(W().f_literal);
        konst(e);
        call(1);
    }
    [[nodiscard]] bool needs_home(Value e) { return head(e) == T::func && scan_.info(e, f_->strict).flags.method && scan_.info(e).home; }
    void object(Value props) {
        const Words& w = W();
        konst(w.f_object);
        int n = 0;
        Value l = props;
        for (; el::consp(l) && n < 60; l = el::XCDR(l), ++n) {
            const Value p = el::XCAR(l), k = nth(p, 1);
            if (head(p) != T::prop || !named_p(k) || is_text(nth(k, 1), "__proto__") || needs_home(nth(p, 2))) break;
            key(k);
            expr(nth(p, 2), nth(k, 1));
        }
        call(2 * n);
        const int o = f_->depth - 1;
        each(l, [&](Value p) {
            const T h = head(p);
            const Value k = nth(p, 1), e = nth(p, 2);
            if (h == T::cover) fail("Invalid shorthand property");
            if (h == T::spread || (h == T::prop && head(k) == T::str && is_text(nth(k, 1), "__proto__"))) {
                konst(h == T::spread ? w.f_copy_props : w.f_set_proto);
                ref(o);
                expr(h == T::spread ? k : e);
                call(2);
                drop(1);
                return;
            }
            const bool home = needs_home(e);
            if (home) {
                f_->scopes.emplace_back();
                f_->scopes.back().add({w.home, f_->depth, true});
                ref(o);
                op(67, 0);
            }
            konst(h == T::get ? w.f_getter : h == T::set ? w.f_setter : w.f_define);
            ref(o);
            key(k);
            expr(e, head(k) == T::str || head(k) == T::num ? printed(nth(k, 1)) : Qnil);
            call(3);
            drop(1);
            if (home) {
                f_->scopes.pop_back();
                drop(1);
            }
        });
    }
    void klass(Value c, Value name) {
        const Words& w = W();
        const ClassParts parts = scan_.class_parts(c);
        const int d = f_->depth;
        const Value own = nth(c, 1), super = nth(c, 2);
        scoped([&] {
            {
                Scope& s = f_->scopes.back();
                s.add({w.fn, d, true});
                s.add({w.home, d + 1, true});
                if (!el::nilp(parts.fields)) s.add({w.fields, d + 2, true});
                if (!el::nilp(own)) s.add({own, d, true, true});
            }
            for (int i = 0; i < 3; ++i) {
                konst(Qnil);
                op(67, 0);
            }
            konst(w.f_class);
            closure(parts.ctor, !el::nilp(own) ? name_of(own) : !el::nilp(name) ? name : w.empty_name);
            konst(el::boolv(!el::nilp(super)));
            if (!el::nilp(super)) expr(super);
            else konst(Qnil);
            ref(d);
            ref(d + 1);
            call(5);
            drop(1);
            if (!el::nilp(parts.fields)) {
                ref(d + 2);
                closure(parts.fields, w.empty_name);
                op(160, -1);
                drop(1);
            }
            const auto member = [&](Value m) {
                const bool block = head(m) == T::static_, stat = block || !el::nilp(nth(m, 1));
                if (stat) {   // `super' in it is the parent class
                    f_->scopes.emplace_back();
                    f_->scopes.back().add({w.home, d, true});
                }
                if (block) {
                    closure(nth(m, 1), w.empty_name);
                    ref(d);
                    op(64, 0);
                    call(1);
                } else {
                    const Value k = nth(m, 2);
                    konst(head(m) == T::get ? w.f_hidden_getter : head(m) == T::set ? w.f_hidden_setter : w.f_define_hidden);
                    ref(stat ? d : d + 1);
                    op(64, 0);
                    key(k);
                    closure(nth(m, 3), head(k) == T::str || head(k) == T::privname ? printed(nth(k, 1)) : Qnil);
                    call(3);
                }
                drop(1);
                if (stat) f_->scopes.pop_back();
            };
            // (what a class does with itself comes after all its methods)
            for (const bool block : {false, true})
                for (const Value m : parts.members)
                    if ((head(m) == T::static_) == block) member(m);
            // what stays when the scope goes: the class, where its box was
            ref(d);
            op(64, 0);
            store(d);
            f_->scopes.back() = {};
            drop(2);
            deep(-1);
        });
        deep(1);
    }
};

/// Do `f` with nothing collected meanwhile, and what is wrong with the script as a signal.
template <class F> [[nodiscard]] Value compiling(F&& f) {
    std::string what;
    {
        struct Still { bool was = std::exchange(el::gc_inhibit, true); ~Still() { el::gc_inhibit = was; } } still;
        try {
            return f();
        } catch (const JsSyntax& e) {
            what = e.what;
        }
    }
    el::xsignal2(el::intern("web-js-syntax"), el::make_string_auto(what), el::make_fixnum(0));
}

[[nodiscard]] Value compile_later(Value how) {
    return compiling([&] {
        Script& s = *el::native_of<Script>(el::XCAR(how));
        const auto i = static_cast<std::size_t>(el::xfixnum(el::XCDR(how)));
        const Later l = s.later[i];
        const Value out = Compiler(s, el::XCAR(how)).function(l.f, l.captures, l.name, l.meta);
        s.later[i] = {};
        return out;
    });
}

} // namespace

using namespace el;

EL_INIT(js_compile) {

// (TREE TEXT URL IMPORTS MODULE) → the function of a script, or of a module
DEFUN("eemacs--js-compile", (Value tree, Value text, Value url, Value imports, Value module) -> Value {
    return compiling([&] {
        auto* const s = new Script;
        s->tree = tree;
        s->source = text;
        s->url = url;
        s->imports = imports;
        const Value box = make_native(PVec::Other, s);
        Compiler c(*s, box);
        return nilp(module) ? c.program() : c.module();
    });
});
// (HOW) → the byte-code of a function left for later
DEFUN("eemacs--js-compile-later", (Value how) -> Value { return compile_later(how); });

} // EL_INIT

} // namespace eemacs::elisp
