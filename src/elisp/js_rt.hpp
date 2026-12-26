// eemacs::elisp::js — how a script's values are kept (web-js.el), for the
// natives that work on them (js_runtime.cpp, js_lib.cpp).
//
// An object is the record [js PROTO PROPS CLASS DATA HANDLER FIXED], an array
// one slot longer (its length; DATA the vector of its elements). PROPS is a
// property list till it is long, then a hash table; a key is a symbol.
// A function is a Lisp one: its properties are in its holder (wjs--functions).
#pragma once

#include <cstdint>
#include <string_view>

#include "gc/heap.hpp"
#include "prims/defun.hpp"

namespace el {
Value hash_table_get(Value h, Value k, Value dflt);
void  hash_table_put(Value h, Value k, Value v);
void  hash_table_each(Value hv, void (*fn)(void*, Value, Value), void* ctx);
int64_t hash_table_count_of(Value h);
Value make_eq_hash_table();
Value get(Value sym, Value prop);
Value make_string_joined(std::string_view a, std::string_view b, int64_t nchars, bool multibyte);
}

namespace eemacs::elisp::js {

using el::Value;

struct Names {
#define X(id, text) Value id = el::intern(text);
    X(js, "js") X(slot, "wjs-slot") X(meta, "wjs-meta") X(null, ":null") X(false_, ":false") X(length, "length") X(prototype, "prototype") X(name, "name")
    X(get, "get") X(watched, "wjs-watched") X(protos, "wjs--protos") X(functions, "wjs--functions") X(global, "wjs--global") X(lexical, "wjs--lexical")
    X(none, "wjs--none") X(Object, "Object") X(Array, "Array") X(String, "String") X(Number, "Number") X(Boolean, "Boolean") X(Function, "Function") X(class_, "class")
    X(function_own, "wjs--function-own") X(symbol, "wjs-symbol") X(private_, "wjs-private") X(frozen, "frozen") X(constructor, "constructor")
    X(species, "wjs@species") X(iterator, "wjs@iterator") X(spreadable, "wjs@isConcatSpreadable") X(done, "wjs--done") X(RegExp, "RegExp") X(Map, "Map") X(Set, "Set")
    X(l_get, "wjs-get/lisp") X(l_get_el, "wjs-get-el/lisp") X(l_put, "wjs-put/lisp") X(l_put_el, "wjs-put-el/lisp") X(l_add, "wjs-add/lisp") X(l_sub, "wjs-sub/lisp")
    X(l_mul, "wjs-mul/lisp") X(l_div, "wjs-div/lisp") X(l_rem, "wjs-rem/lisp") X(l_lt, "wjs-lt/lisp") X(l_gt, "wjs-gt/lisp") X(l_le, "wjs-le/lisp") X(l_ge, "wjs-ge/lisp")
    X(l_and, "wjs-and/lisp") X(l_or, "wjs-or/lisp") X(l_xor, "wjs-xor/lisp") X(l_shl, "wjs-shl/lisp") X(l_shr, "wjs-shr/lisp") X(l_ushr, "wjs-ushr/lisp")
    X(l_inc, "wjs-inc/lisp") X(l_dec, "wjs-dec/lisp") X(l_equal, "wjs-equal/lisp") X(l_object, "wjs-object/lisp") X(l_global_ref, "wjs-global-ref/lisp") X(l_typeof, "wjs-typeof/lisp") X(l_in, "wjs-in/lisp") X(l_key_of, "wjs-key-of/lisp") X(l_to_number, "wjs-to-number/lisp")
    X(l_number, "wjs-number/lisp") X(l_instanceof, "wjs-instanceof/lisp") X(l_list_array, "wjs-list-array/lisp") X(l_call, "wjs-call/lisp") X(has_instance, "wjs@hasInstance") X(Arguments, "Arguments")
#undef X
};
[[nodiscard]] const Names& N();

constexpr std::int64_t kWhole = 9007199254740992;   // integers past this are floats

[[nodiscard]] inline Value* items(Value v) { return el::xvector(v)->items(); }
[[nodiscard]] inline std::uint64_t size_of(Value v) { return el::xvec(v)->size; }
[[nodiscard]] inline bool function_p(Value v) { return el::closurep(v) || el::subrp(v); }
[[nodiscard]] inline bool object_p(Value v) { return el::recordp(v) || function_p(v); }
[[nodiscard]] inline bool array_p(Value v) { return el::recordp(v) && size_of(v) == 8; }
/// An array whose elements are all there is to it: no handler, nothing fixed.
[[nodiscard]] inline bool plain_array_p(Value v) { return array_p(v) && el::nilp(items(v)[5]) && el::nilp(items(v)[6]); }
[[nodiscard]] inline bool slot_p(Value v) { return el::recordp(v) && items(v)[0] == N().slot; }
[[nodiscard]] inline bool nothing(Value v) { return el::nilp(v) || v == N().null; }
[[nodiscard]] inline Value none() { return el::symbol_value(N().none); }
[[nodiscard]] inline Value prototype(Value cls) { return el::hash_table_get(el::symbol_value(N().protos), cls, Qnil); }
[[nodiscard]] inline bool plain_number(Value v) { return el::fixnump(v) || el::floatp(v); }
[[nodiscard]] inline double real(Value v) { return el::fixnump(v) ? static_cast<double>(el::xfixnum(v)) : el::xfloat(v); }
[[nodiscard]] inline Value bool_of(bool b) { return b ? Qt : N().false_; }

template <class... A> [[nodiscard]] Value lisp(Value f, A... a) {
    Value args[] = {a...};
    return el::funcall(f, args, sizeof...(A));
}

/// Object `o`'s own `k` as it is kept, or `none`.
[[nodiscard]] Value own(Value o, Value k, Value none);
/// `k` in `p` or in what it inherits from, for `self`.
[[nodiscard]] Value find(Value p, Value k, Value self);
[[nodiscard]] Value get_name(Value o, Value k);
[[nodiscard]] Value get_el(Value o, Value k);
[[nodiscard]] Value put_name(Value o, Value k, Value v);
[[nodiscard]] Value put_el(Value o, Value k, Value v);
/// `k` as a property's symbol, or nil when Lisp has to say (an index, a number, an odd name).
[[nodiscard]] Value plain_key(Value k);
[[nodiscard]] bool truth(Value v);
[[nodiscard]] bool same(Value a, Value b);
[[nodiscard]] Value make_array(const Value* v, std::int64_t n);
/// An array of the vector `data`, `n` of it used.
[[nodiscard]] Value array_of(Value data, std::int64_t n);
[[nodiscard]] Value make_object(Value proto, Value props);
/// Set own `k` of record `o`, whatever it is now (wjs--put-raw).
void put_raw(Value o, Value k, Value v);
/// wjs-string of what is no object, or nil when Lisp has to say (js_lib.cpp).
[[nodiscard]] Value text_of(Value v);
/// Make array `a` hold `n` (wjs--grow); false when Lisp has to (too long).
[[nodiscard]] bool grow(Value a, std::int64_t n);

} // namespace eemacs::elisp::js
