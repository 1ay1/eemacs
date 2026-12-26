// eemacs::elisp — JavaScript's text as the tree web-js-parse.el describes,
// read natively: scripts are megabytes, and every one a page has is read
// before the page can be used. The Lisp parser is the model, form by form;
// tests/elisp compares the two.

#include "js_parse.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace el {
Value parse_number(std::string_view s, int base, bool lax);   // elispp's reader
}

namespace eemacs::elisp {

namespace {

using el::cons;
using el::list;
using el::Value;

/// Symbols the parser looks for or writes, interned once.
#define EEMACS_JS_SYMBOLS(X)                                                                                                          \
    X(assign) X(id) X(member) X(yield) X(in) X(of) X(cond) X(instanceof) X(privname) X(hasprivate) X(logical) X(binary) X(unary)       \
    X(update) X(num) X(str) X(bigint) X(tmpl) X(tagged) X(call) X(chain) X(regex) X(function) X(null) X(super) X(import) X(importmeta) \
    X(importcall) X(async) X(spread) X(seq) X(prest) X(func) X(array) X(object) X(get) X(set) X(prop) X(cover) X(computed)             \
    X(newtarget) X(block) X(field) X(method) X(parr) X(pobj) X(pdef) X(var) X(let) X(empty) X(fdecl) X(cdecl) X(dowhile) X(forof)     \
    X(forin) X(label) X(with) X(expr) X(from) X(as) X(exportfrom) X(exportdefault) X(await) X(debugger) X(extends) X(finally)

struct Symbols {
#define X(name) Value name = el::intern(#name);
    EEMACS_JS_SYMBOLS(X)
#undef X
    Value priv = el::intern("private"), this_ = el::intern("this"), true_ = el::intern("true"), false_ = el::intern("false"), class_ = el::intern("class"),
          new_ = el::intern("new"), typeof_ = el::intern("typeof"), void_ = el::intern("void"), delete_ = el::intern("delete"), static_ = el::intern("static"),
          if_ = el::intern("if"), else_ = el::intern("else"), for_ = el::intern("for"), while_ = el::intern("while"), do_ = el::intern("do"),
          return_ = el::intern("return"), break_ = el::intern("break"), continue_ = el::intern("continue"), throw_ = el::intern("throw"), try_ = el::intern("try"),
          catch_ = el::intern("catch"), switch_ = el::intern("switch"), case_ = el::intern("case"), default_ = el::intern("default"), const_ = el::intern("const"),
          export_ = el::intern("export"), k_arrow = el::intern(":arrow"), k_async = el::intern(":async"), k_gen = el::intern(":gen"), k_beg = el::intern(":beg"),
          k_end = el::intern(":end"), k_method = el::intern(":method");
};
[[nodiscard]] const Symbols& S() {
    static const Symbols s;
    return s;
}

// ── punctuators ─────────────────────────────────────────────────────────

enum P : std::uint8_t {
    p_none, p_lparen, p_rparen, p_lbrace, p_rbrace, p_lbracket, p_rbracket, p_semi, p_comma, p_tilde, p_colon, p_at,
    p_ushr_eq, p_dots, p_eq3, p_ne3, p_pow_eq, p_shl_eq, p_shr_eq, p_ushr, p_and_eq, p_or_eq, p_nul_eq, p_arrow, p_eq2, p_ne, p_le, p_ge, p_and, p_or, p_nul,
    p_opt, p_inc, p_dec, p_add_eq, p_sub_eq, p_mul_eq, p_div_eq, p_mod_eq, p_band_eq, p_bor_eq, p_xor_eq, p_shl, p_shr, p_pow, p_add, p_sub, p_mul, p_div,
    p_mod, p_band, p_bor, p_xor, p_not, p_lt, p_gt, p_eq, p_quest, p_dot, p_count
};
constexpr std::array<std::string_view, p_count> kPunc{
    "", "(", ")", "{", "}", "[", "]", ";", ",", "~", ":", "@", ">>>=", "...", "===", "!==", "**=", "<<=", ">>=", ">>>", "&&=", "||=", "??=", "=>", "==", "!=",
    "<=", ">=", "&&", "||", "??", "?.", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", "**", "+", "-", "*", "/", "%", "&", "|", "^",
    "!", "<", ">", "=", "?", "."};
[[nodiscard]] Value punc_symbol(P p) {
    static const std::array<Value, p_count> all = [] {
        std::array<Value, p_count> a{};
        for (std::size_t i = 1; i < p_count; ++i) a[i] = el::intern(kPunc[i]);
        return a;
    }();
    return all[p];
}
/// How strongly an operator binds; 0: it isn't one between two.
constexpr std::array<std::uint8_t, p_count> kBinds = [] {
    std::array<std::uint8_t, p_count> b{};
    b[p_nul] = 1;
    b[p_or] = 2;
    b[p_and] = 3;
    b[p_bor] = 4;
    b[p_xor] = 5;
    b[p_band] = 6;
    b[p_eq2] = b[p_ne] = b[p_eq3] = b[p_ne3] = 7;
    b[p_lt] = b[p_gt] = b[p_le] = b[p_ge] = 8;
    b[p_shl] = b[p_shr] = b[p_ushr] = 9;
    b[p_add] = b[p_sub] = 10;
    b[p_mul] = b[p_div] = b[p_mod] = 11;
    b[p_pow] = 12;
    return b;
}();
[[nodiscard]] constexpr bool assigns(P p) {
    return p == p_eq || p == p_ushr_eq || p == p_pow_eq || p == p_shl_eq || p == p_shr_eq || p == p_and_eq || p == p_or_eq || p == p_nul_eq || (p >= p_add_eq && p <= p_xor_eq);
}
/// The punctuators by their first byte, the longest first.
[[nodiscard]] const std::array<std::vector<P>, 128>& by_first() {
    static const auto all = [] {
        std::array<std::vector<P>, 128> a;
        for (std::size_t len = 4; len > 0; --len)
            for (std::size_t i = 1; i < p_count; ++i)
                if (kPunc[i].size() == len) a[static_cast<std::size_t>(kPunc[i][0])].push_back(static_cast<P>(i));
        return a;
    }();
    return all;
}

constexpr std::array<bool, 256> kNameByte = [] {
    std::array<bool, 256> a{};
    for (int c = 0; c < 256; ++c) a[static_cast<std::size_t>(c)] = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$';
    return a;
}();

enum class Kind : std::uint8_t { none, id, num, bigint, str, tmpl, punc, priv, eof };

constexpr int kDeepest = 6000;

class Parser {
  public:
    explicit Parser(std::string_view s, bool plain) : s_(s), n_(s.size()), plain_(plain) {
        if (!plain_) {   // how many characters are before every 256th byte
            std::int64_t c = 0;
            for (std::size_t i = 0; i < n_; ++i) {
                if (i % 256 == 0) marks_.push_back(c);
                c += (byte(i) & 0xC0) != 0x80;
            }
            marks_.push_back(c);
        }
    }

    [[nodiscard]] Value program(bool module) {
        async_ = module;
        next();
        List all;
        while (tk_ != Kind::eof) all.add(statement());
        return all.head;
    }

  private:
    // ── the text ────────────────────────────────────────────────────────
    std::string_view s_;
    std::size_t      n_;
    bool             plain_;   // all of it ASCII: a byte is a character
    std::vector<std::int64_t> marks_;
    std::unordered_map<std::string_view, Value> names_;

    // ── the token ───────────────────────────────────────────────────────
    std::size_t pos_ = 0, ts_ = 0, last_ = 0;
    Kind        tk_ = Kind::none;
    P           p_ = p_none;
    Value       tv_ = Qnil;
    bool        nl_ = false, esc_ = false;
    bool        noin_ = false, gen_ = false, async_ = false;
    Value       arrow_ = Qnil;   // the arrow function just read: nothing can be applied to it
    int         depth_ = 0;

    /// A list, built from its beginning.
    struct List {
        Value head = Qnil, tail = Qnil;
        void add(Value v) {
            const Value c = cons(v, Qnil);
            if (el::nilp(head)) head = c;
            else el::xcons(tail)->cdr = c;
            tail = c;
        }
    };
    /// `v` is `now` until the end of the scope.
    template <class T> struct Let {
        T& v;
        T  was;
        Let(T& v_, T now) : v(v_), was(v_) { v = now; }
        Let(const Let&) = delete;
        Let& operator=(const Let&) = delete;
        ~Let() { v = was; }
    };
    struct Deep {
        Parser& p;
        explicit Deep(Parser& q) : p(q) {
            if (++p.depth_ > kDeepest) p.fail("Too deeply nested");
        }
        Deep(const Deep&) = delete;
        Deep& operator=(const Deep&) = delete;
        ~Deep() { --p.depth_; }
    };

    [[nodiscard]] unsigned byte(std::size_t i) const { return static_cast<unsigned char>(s_[i]); }
    [[nodiscard]] unsigned at(std::size_t i) const { return i < n_ ? byte(i) : 0u; }
    /// The number of the character at byte `i`.
    [[nodiscard]] std::int64_t index(std::size_t i) const {
        if (plain_) return static_cast<std::int64_t>(i);
        std::int64_t c = marks_[i / 256];
        for (std::size_t k = i - i % 256; k < i; ++k) c += (byte(k) & 0xC0) != 0x80;
        return c;
    }
    [[nodiscard]] Value place(std::size_t i) const { return el::make_fixnum(index(i)); }
    [[nodiscard]] static std::size_t length_of(unsigned lead) { return lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : lead < 0xF8 ? 4 : 5; }
    [[nodiscard]] static std::uint32_t decode(std::string_view s, std::size_t i) {
        const unsigned b = static_cast<unsigned char>(s[i]);
        const std::size_t len = length_of(b);
        if (len == 1) return b;
        std::uint32_t c = b & (0x7Fu >> len);
        for (std::size_t k = 1; k < len && i + k < s.size(); ++k) c = c << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
        return c;
    }
    static void encode(std::string& o, std::uint32_t c) {
        if (c < 0x80) o += static_cast<char>(c);
        else if (c < 0x800) { o += static_cast<char>(0xC0 | c >> 6); o += static_cast<char>(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += static_cast<char>(0xE0 | c >> 12); o += static_cast<char>(0x80 | (c >> 6 & 63)); o += static_cast<char>(0x80 | (c & 63)); }
        else { o += static_cast<char>(0xF0 | (c >> 18 & 7)); o += static_cast<char>(0x80 | (c >> 12 & 63)); o += static_cast<char>(0x80 | (c >> 6 & 63)); o += static_cast<char>(0x80 | (c & 63)); }
    }
    [[nodiscard]] static Value text(std::string_view s) {
        bool wide = false;
        for (const char c : s) wide = wide || (static_cast<unsigned char>(c) & 0x80) != 0;
        return el::make_string(s, wide);
    }
    [[nodiscard]] Value name_symbol(std::string_view s) {
        const auto [it, fresh] = names_.try_emplace(s, Qnil);
        if (fresh) it->second = el::intern(s);
        return it->second;
    }

    [[noreturn]] void fail(std::string what) const { throw JsSyntax{std::move(what), index(std::min(ts_, n_))}; }
    [[nodiscard]] std::string shown() const {
        if (el::symbolp(tv_) && !el::nilp(tv_)) return std::string(el::symbol_name(tv_));
        if (el::stringp(tv_)) return std::string(el::xstring(tv_)->sv());
        return tk_ == Kind::num ? "number" : "token";
    }

    // ── reading tokens ──────────────────────────────────────────────────
    [[nodiscard]] static bool odd_name_char(std::uint32_t c) {
        if (c == 0x2028 || c == 0x2029 || c == 0xA0 || c == 0xFEFF || c == 0x3000) return false;
        if (c == 0x200C || c == 0x200D) return true;
        static std::unordered_map<std::uint32_t, bool> known;
        const auto [it, fresh] = known.try_emplace(c, false);
        if (fresh) it->second = js_name_char(c);
        return it->second;
    }
    /// How many bytes of a name are at `i`: 0 when none.
    [[nodiscard]] std::size_t name_char(std::size_t i) const {
        if (i >= n_) return 0;
        const unsigned c = byte(i);
        if (kNameByte[c]) return 1;
        return c >= 0x80 && odd_name_char(decode(s_, i)) ? length_of(c) : 0;
    }
    [[nodiscard]] std::size_t line_end(std::size_t i) const {
        const std::size_t e = s_.find('\n', i);
        return e == std::string_view::npos ? n_ : e;
    }
    void skip() {
        std::size_t i = pos_;
        while (i < n_) {
            const unsigned c = byte(i);
            if (c == ' ' || c == '\t' || c == '\v' || c == '\f') ++i;
            else if (c == '\n' || c == '\r') { ++i; nl_ = true; }
            else if (c == '/' && at(i + 1) == '/') i = line_end(i);
            else if (c == '/' && at(i + 1) == '*') {
                const std::size_t e = s_.find("*/", i + 2);
                if (e == std::string_view::npos) fail("A comment isn't closed");
                if (s_.substr(i, e - i).find('\n') != std::string_view::npos) nl_ = true;
                i = e + 2;
            } else if (c == '<' && s_.compare(i, 4, "<!--") == 0) i = line_end(i);
            else if (c == '-' && nl_ && s_.compare(i, 3, "-->") == 0) i = line_end(i);
            else if (c == '#' && i == 0 && at(1) == '!') i = line_end(i);
            else if (c >= 0x80) {
                const std::uint32_t u = decode(s_, i);
                if (u == 0x2028 || u == 0x2029) nl_ = true;
                else if (!(u == 0xA0 || u == 0xFEFF || u == 0x3000 || (u >= 0x2000 && u <= 0x200A) || u == 0x202F || u == 0x205F)) break;
                i += length_of(c);
            } else break;
        }
        pos_ = i;
    }
    void next() {
        last_ = pos_;
        nl_ = esc_ = false;
        p_ = p_none;
        skip();
        ts_ = pos_;
        if (pos_ >= n_) { tk_ = Kind::eof; tv_ = Qnil; return; }
        const unsigned c = byte(pos_);
        if (kNameByte[c] && !(c >= '0' && c <= '9')) { tk_ = Kind::id; tv_ = name(); return; }
        if ((c >= '0' && c <= '9') || (c == '.' && at(pos_ + 1) >= '0' && at(pos_ + 1) <= '9')) { number(); return; }
        if (c == '"' || c == '\'') { string(static_cast<char>(c)); return; }
        if (c == '`') { tk_ = Kind::tmpl; tv_ = Qnil; ++pos_; return; }
        if (c == '#') { ++pos_; tv_ = name(); tk_ = Kind::priv; return; }
        if (c < 128 && c != '\\')
            for (P p : by_first()[c])
                if (s_.compare(pos_, kPunc[p].size(), kPunc[p]) == 0) {
                    if (p == p_opt && at(pos_ + 2) >= '0' && at(pos_ + 2) <= '9') p = p_quest;   // a?.5:1 is a condition
                    tk_ = Kind::punc;
                    p_ = p;
                    tv_ = punc_symbol(p);
                    pos_ += kPunc[p].size();
                    return;
                }
        if (c == '\\' || name_char(pos_) != 0) { tk_ = Kind::id; tv_ = name(); return; }
        fail("Unexpected character");
    }
    [[nodiscard]] Value name() {
        const std::size_t from = pos_;
        std::size_t i = pos_;
        while (i < n_ && kNameByte[byte(i)]) ++i;
        if (i >= n_ || (byte(i) < 0x80 && byte(i) != '\\')) {
            if (i == from) fail("A name was expected");
            pos_ = i;
            return name_symbol(s_.substr(from, i - from));
        }
        std::string whole(s_.substr(from, i - from));
        for (;;) {
            if (const std::size_t len = name_char(i); len != 0) {
                whole.append(s_, i, len);
                i += len;
            } else if (at(i) == '\\' && at(i + 1) == 'u') {
                const auto [u, end] = escape_u(s_, i + 2);
                encode(whole, u);
                i = end;
                esc_ = true;
            } else break;
        }
        if (i == from) fail("A name was expected");
        pos_ = i;
        return el::intern(whole);
    }
    [[nodiscard]] static int hex(unsigned c) { return c >= '0' && c <= '9' ? static_cast<int>(c - '0') : c >= 'a' && c <= 'f' ? static_cast<int>(c - 'a' + 10) : c >= 'A' && c <= 'F' ? static_cast<int>(c - 'A' + 10) : -1; }
    /// Four hexadecimal digits at `i`, or -1.
    [[nodiscard]] static int hex4(std::string_view s, std::size_t i) {
        if (i + 4 > s.size()) return -1;
        int v = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            const int h = hex(static_cast<unsigned char>(s[i + k]));
            if (h < 0) return -1;
            v = v * 16 + h;
        }
        return v;
    }
    /// The character of \u at `i` (past the u), and where it ends. A pair of surrogates is one.
    [[nodiscard]] std::pair<std::uint32_t, std::size_t> escape_u(std::string_view s, std::size_t i) const {
        if (i < s.size() && s[i] == '{') {
            const std::size_t e = s.find('}', i);
            if (e == std::string_view::npos) fail("Invalid Unicode escape");
            std::uint32_t v = 0;
            for (std::size_t k = i + 1; k < e; ++k) {
                const int h = hex(static_cast<unsigned char>(s[k]));
                if (h < 0) break;
                v = v * 16 + static_cast<std::uint32_t>(h);
                if (v > 0x10FFFF) fail("Invalid Unicode escape");
            }
            return {v, e + 1};
        }
        const int c = hex4(s, i);
        if (c < 0) fail("Invalid Unicode escape");
        if (c >= 0xD800 && c <= 0xDBFF && i + 6 <= s.size() && s[i + 4] == '\\' && s[i + 5] == 'u')
            if (const int d = hex4(s, i + 6); d >= 0xDC00 && d <= 0xDFFF) return {0x10000u + (static_cast<std::uint32_t>(c - 0xD800) << 10) + static_cast<std::uint32_t>(d - 0xDC00), i + 10};
        return {static_cast<std::uint32_t>(c), i + 4};
    }
    /// A number as JavaScript's are kept: whole ones as integers.
    [[nodiscard]] static Value whole(double x) {
        if (x == std::trunc(x) && std::abs(x) < 9007199254740992.0 && !(x == 0 && std::signbit(x))) return el::make_integer(static_cast<std::int64_t>(x));
        return el::make_float(x);
    }
    void number() {
        std::string t;
        const auto digits = [&](std::size_t& i, auto&& ok) {
            while (i < n_ && (ok(byte(i)) || byte(i) == '_')) {
                if (byte(i) != '_') t += s_[i];
                ++i;
            }
        };
        std::size_t i = pos_;
        const unsigned kind = at(i + 1) | 32u;
        const int base = byte(i) != '0' ? 10 : kind == 'x' ? 16 : kind == 'b' ? 2 : kind == 'o' ? 8 : 10;
        if (base != 10) {
            i += 2;
            digits(i, [&](unsigned c) { const int h = hex(c); return h >= 0 && h < base; });
            if (t.empty()) fail("Invalid number");
            pos_ = i;
            Value v = el::parse_number(t, base, true);
            if (at(i) == 'n') { ++pos_; tk_ = Kind::bigint; }
            else {
                tk_ = Kind::num;
                if (!el::fixnump(v) || el::xfixnum(v) > 9007199254740992) v = el::make_float(as_double(t, base));
            }
            tv_ = v;
        } else {
            const auto dec = [](unsigned c) { return c >= '0' && c <= '9'; };
            digits(i, dec);
            bool plain = true;
            if (at(i) == '.') {
                plain = false;
                t += '.';
                ++i;
                digits(i, dec);
            }
            if ((at(i) | 32u) == 'e') {
                std::size_t k = i + 1;
                if (at(k) == '+' || at(k) == '-') ++k;
                if (dec(at(k))) {
                    plain = false;
                    t += 'e';
                    if (at(i + 1) == '-') t += '-';
                    while (dec(at(k))) t += s_[k++];
                    i = k;
                }
            }
            pos_ = i;
            if (plain && at(i) == 'n') {
                ++pos_;
                tk_ = Kind::bigint;
                tv_ = el::parse_number(t, 10, true);
            } else {
                tk_ = Kind::num;
                if (plain && t.size() > 1 && t[0] == '0' && t.find_first_not_of("01234567") == std::string::npos) tv_ = el::parse_number(t, 8, true);
                else if (plain && t.size() < 16) {
                    std::int64_t v = 0;
                    for (const char c : t) v = v * 10 + (c - '0');
                    tv_ = el::make_fixnum(v);
                } else {
                    double v = 0;
                    if (std::from_chars(t.data(), t.data() + t.size(), v).ec != std::errc{}) v = std::strtod(t.c_str(), nullptr);
                    tv_ = whole(v);
                }
            }
        }
        if (name_char(pos_) != 0) fail("Invalid number");
    }
    [[nodiscard]] static double as_double(const std::string& digits, int base) {
        double v = 0;
        for (const char c : digits) v = v * base + hex(static_cast<unsigned char>(c));
        return v;
    }
    void string(char q) {
        const std::size_t from = pos_ + 1;
        std::size_t i = from;
        bool plain = true;
        for (;; ++i) {
            if (i >= n_) fail("A string isn't closed");
            const char c = s_[i];
            if (c == q) break;
            if (c == '\n') fail("A string isn't closed");
            if (c == '\\') {
                plain = false;
                ++i;   // (of a character of many bytes the rest is none of what is looked for)
            }
        }
        pos_ = i + 1;
        tk_ = Kind::str;
        const std::string_view v = s_.substr(from, i - from);
        tv_ = plain ? text(v) : text(unescape(v));
    }
    /// `s` with its backslashes meant.
    [[nodiscard]] std::string unescape(std::string_view s) const {
        std::string o;
        o.reserve(s.size());
        for (std::size_t i = 0; i < s.size();) {
            const std::size_t b = s.find('\\', i);
            o.append(s, i, b == std::string_view::npos ? std::string_view::npos : b - i);
            if (b == std::string_view::npos) break;
            if (b + 1 >= s.size()) { o += '\\'; break; }
            const char c = s[b + 1];
            i = b + 2;
            switch (c) {
                case 'n': o += '\n'; break;
                case 't': o += '\t'; break;
                case 'r': o += '\r'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'v': o += '\v'; break;
                case 'u': {
                    const auto [u, end] = escape_u(s, i);
                    encode(o, u);
                    i = end;
                    break;
                }
                case 'x': {
                    if (i + 2 > s.size()) fail("Invalid hexadecimal escape");
                    const int a = hex(static_cast<unsigned char>(s[i])), d = hex(static_cast<unsigned char>(s[i + 1]));
                    encode(o, static_cast<std::uint32_t>(a < 0 ? 0 : d < 0 ? a : a * 16 + d));
                    i += 2;
                    break;
                }
                case '\r': if (i < s.size() && s[i] == '\n') ++i; break;
                case '\n': break;
                default:
                    if (c >= '0' && c <= '7') {
                        std::uint32_t v = static_cast<std::uint32_t>(c - '0');
                        for (std::size_t most = c <= '3' ? 2 : 1; most > 0 && i < s.size() && s[i] >= '0' && s[i] <= '7'; --most) v = v * 8 + static_cast<std::uint32_t>(s[i++] - '0');
                        encode(o, v);
                    } else if (static_cast<unsigned char>(c) >= 0x80) {
                        const std::uint32_t u = decode(s, b + 1);
                        const std::size_t len = length_of(static_cast<unsigned char>(c));
                        if (u != 0x2028 && u != 0x2029) o.append(s, b + 1, len);
                        i = b + 1 + len;
                    } else o += c;
            }
        }
        return o;
    }

    // ── asking about the token ──────────────────────────────────────────
    [[nodiscard]] bool is(P p) const { return p_ == p; }
    [[nodiscard]] bool word(Value w) const { return tk_ == Kind::id && tv_ == w && !esc_; }
    bool eat(P p) {
        if (p_ != p) return false;
        next();
        return true;
    }
    bool eat_word(Value w) {
        if (!word(w)) return false;
        next();
        return true;
    }
    void need(P p) {
        if (p_ == p) next();
        else if (tk_ == Kind::eof) fail("Unexpected end of input");
        else fail("Unexpected token " + shown() + ", " + std::string(kPunc[p]) + " was expected");
    }
    struct Peek { Kind kind = Kind::punc; P p = p_none; Value v = Qnil; bool nl = false; };
    [[nodiscard]] Peek peek() {
        const auto was = std::tuple(pos_, ts_, last_, tk_, p_, tv_, nl_, esc_);
        Peek r;
        try {
            next();
            r = {tk_, p_, tv_, nl_};
        } catch (const JsSyntax&) {}
        std::tie(pos_, ts_, last_, tk_, p_, tv_, nl_, esc_) = was;
        return r;
    }
    void semicolon() {
        if (is(p_semi)) next();
        else if (!nl_ && tk_ != Kind::eof && !is(p_rbrace)) fail("Unexpected " + shown());
    }
    [[nodiscard]] static bool reserved(Value w) {
        static const std::vector<Value> all = [] {
            std::vector<Value> v;
            for (const std::string_view s : {"break", "case", "catch", "class", "const", "continue", "debugger", "default", "delete", "do", "else", "enum", "export", "extends", "false",
                                             "finally", "for", "function", "if", "import", "in", "instanceof", "new", "null", "return", "super", "switch", "this", "throw", "true", "try",
                                             "typeof", "var", "void", "while", "with"})
                v.push_back(el::intern(s));
            return v;
        }();
        // (none is longer than ten letters, or has any but small ones)
        const std::string_view n = el::symbol_name(w);
        if (n.size() < 2 || n.size() > 10 || n[0] < 'b' || n[0] > 'w') return false;
        for (const Value v : all)
            if (v == w) return true;
        return false;
    }
    [[nodiscard]] Value ident() {
        if (tk_ != Kind::id || (!esc_ && reserved(tv_))) fail("Unexpected " + shown() + ", a name was expected");
        const Value v = tv_;
        next();
        return v;
    }
    [[nodiscard]] bool arrow_was(Value e) const { return !el::nilp(arrow_) && e == arrow_; }
    [[nodiscard]] static bool head(Value e, Value sym) { return el::consp(e) && el::XCAR(e) == sym; }
    [[nodiscard]] static Value nth(Value l, int n) {
        for (; n > 0 && el::consp(l); --n) l = el::XCDR(l);
        return el::consp(l) ? el::XCAR(l) : Qnil;
    }
    [[nodiscard]] static bool target(Value e) { return head(e, S().id) || head(e, S().member) || head(e, S().priv); }
    [[nodiscard]] Value name_string() const { return el::xsymbol(tv_)->name; }

    // ── expressions ─────────────────────────────────────────────────────
    [[nodiscard]] Value expression() {
        const Value e = assign();
        if (!is(p_comma)) return e;
        List all;
        all.add(S().seq);
        all.add(e);
        while (eat(p_comma)) all.add(assign());
        return all.head;
    }
    [[nodiscard]] Value assign() {
        const Deep deep(*this);
        if (gen_ && word(S().yield)) return yield();
        arrow_ = Qnil;
        Value left = conditional();
        if (!assigns(p_) || arrow_was(left)) return left;
        const P op = p_;
        if (op == p_eq) left = pattern(left);
        else if (!target(left)) fail("Invalid left-hand side in assignment");
        next();
        return list({S().assign, punc_symbol(op), left, assign()});
    }
    [[nodiscard]] Value yield() {
        next();
        if (!nl_ && eat(p_mul)) return list({S().yield, assign(), Qt});
        if (nl_ || tk_ == Kind::eof || is(p_rparen) || is(p_rbracket) || is(p_rbrace) || is(p_comma) || is(p_semi) || is(p_colon) || word(S().in) || word(S().of))
            return list({S().yield, Qnil, Qnil});
        return list({S().yield, assign(), Qnil});
    }
    [[nodiscard]] Value conditional() {
        const Value c = binary(0);
        if (!is(p_quest) || arrow_was(c)) return c;
        next();
        Value a = Qnil;
        {
            const Let in(noin_, false);
            a = assign();
        }
        need(p_colon);
        return list({S().cond, c, a, assign()});
    }
    [[nodiscard]] int binds() const {
        if (tk_ == Kind::punc) return kBinds[p_];
        return word(S().instanceof) || (!noin_ && word(S().in)) ? 8 : 0;
    }
    [[nodiscard]] Value binary(int least) {
        Value left = Qnil;
        if (tk_ == Kind::priv) {   // #x in obj
            const Value n = tv_;
            next();
            if (!word(S().in)) fail("Unexpected private name");
            left = list({S().privname, n});
        } else left = unary();
        for (int b = 0; !arrow_was(left) && (b = binds()) > least;) {
            const P op = p_;
            const Value sym = tv_;
            next();
            const Value right = binary(op == p_pow ? b - 1 : b);
            if (op == p_and || op == p_or || op == p_nul) left = list({S().logical, sym, left, right});
            else if (head(left, S().privname)) left = list({S().hasprivate, nth(left, 1), right});
            else left = list({S().binary, sym, left, right});
        }
        return left;
    }
    [[nodiscard]] Value unary() {
        const Deep deep(*this);
        if (p_ == p_not || p_ == p_tilde || p_ == p_add || p_ == p_sub || p_ == p_inc || p_ == p_dec) {
            const P op = p_;
            next();
            const Value e = unary();
            if (op == p_inc || op == p_dec) return list({S().update, punc_symbol(op), Qt, e});
            if (op == p_sub && head(e, S().num)) {
                const Value v = nth(e, 1);
                if (el::floatp(v)) return list({S().num, el::make_float(-el::xfloat(v))});
                if (el::xfixnum(v) != 0) return list({S().num, el::make_integer(-el::xfixnum(v))});
            }
            return list({S().unary, punc_symbol(op), e});
        }
        if (tk_ == Kind::id && !esc_) {
            if (tv_ == S().typeof_ || tv_ == S().void_ || tv_ == S().delete_) {
                const Value op = tv_;
                next();
                return list({S().unary, op, unary()});
            }
            if (async_ && tv_ == S().await) {
                next();
                return list({S().await, unary()});
            }
        }
        const Value e = postfix(primary(), true);
        if ((is(p_inc) || is(p_dec)) && !nl_ && target(e)) {
            const Value op = tv_;
            next();
            return list({S().update, op, Qnil, e});
        }
        return e;
    }
    [[nodiscard]] Value arguments() {
        const Let in(noin_, false);
        List all;
        while (!is(p_rparen)) {
            all.add(eat(p_dots) ? list({S().spread, assign()}) : assign());
            if (!is(p_rparen)) need(p_comma);
        }
        next();
        arrow_ = Qnil;
        return all.head;
    }
    [[nodiscard]] Value inner() {   // [ ... ]
        next();
        Value k = Qnil;
        {
            const Let in(noin_, false);
            k = expression();
        }
        need(p_rbracket);
        return k;
    }
    [[nodiscard]] Value postfix(Value e, bool calls) {
        if (arrow_was(e)) return e;
        bool chain = false;
        for (;;) {
            if (tk_ == Kind::tmpl) e = cons(S().tagged, cons(e, el::XCDR(templ())));
            else if (is(p_dot)) {
                next();
                if (tk_ == Kind::priv) e = list({S().priv, e, tv_, Qnil});
                else if (tk_ != Kind::id) fail("Unexpected " + shown() + " after `.'");
                else e = list({S().member, e, list({S().str, name_string()}), Qnil});
                next();
            } else if (is(p_lbracket)) {
                const Value k = inner();
                arrow_ = Qnil;
                e = list({S().member, e, k, Qnil});
            } else if (calls && is(p_lparen)) {
                next();
                const Value a = arguments();
                e = list({S().call, e, a, Qnil});
            } else if (calls && is(p_opt)) {
                chain = true;
                next();
                if (is(p_lparen)) {
                    next();
                    const Value a = arguments();
                    e = list({S().call, e, a, Qt});
                } else if (is(p_lbracket)) {
                    const Value k = inner();
                    e = list({S().member, e, k, Qt});
                } else if (tk_ == Kind::priv) {
                    e = list({S().priv, e, tv_, Qt});
                    next();
                } else {
                    if (tk_ != Kind::id) fail("Unexpected token after `?.'");
                    e = list({S().member, e, list({S().str, name_string()}), Qt});
                    next();
                }
            } else break;
        }
        return chain ? list({S().chain, e}) : e;
    }
    [[nodiscard]] Value templ() {
        List cooked, raw, exprs;
        for (;;) {
            const std::size_t from = pos_;
            std::size_t i = from;
            bool close = false;
            for (;; ++i) {
                if (i >= n_) fail("A template isn't closed");
                if (s_[i] == '\\') ++i;
                else if (s_[i] == '`') { close = true; break; }
                else if (s_[i] == '$' && at(i + 1) == '{') break;
            }
            std::string r(s_.substr(from, i - from));
            for (std::size_t k = 0; (k = r.find("\r\n", k)) != std::string::npos;) r.erase(k, 1);
            const Value rv = text(r);
            raw.add(rv);
            if (r.find('\\') == std::string::npos) cooked.add(rv);
            else {
                Value c = Qnil;
                try {
                    c = text(unescape(r));
                } catch (const JsSyntax&) {}
                cooked.add(c);
            }
            if (close) {
                pos_ = i + 1;
                break;
            }
            pos_ = i + 2;
            next();
            {
                const Let in(noin_, false);
                exprs.add(expression());
            }
            if (!is(p_rbrace)) fail("A template's ${ isn't closed");   // (its text goes on right after)
        }
        next();
        arrow_ = Qnil;
        return list({S().tmpl, cooked.head, raw.head, exprs.head});
    }
    [[nodiscard]] Value regexp() {
        const std::size_t from = ts_ + 1;
        std::size_t i = from;
        for (bool set = false;; ++i) {
            if (i >= n_ || s_[i] == '\n') fail("A regular expression isn't closed");
            const char c = s_[i];
            if (c == '/' && !set) break;
            if (c == '\\') ++i;
            else if (c == '[') set = true;
            else if (c == ']') set = false;
        }
        std::size_t e = i + 1;
        while (const std::size_t len = name_char(e)) e += len;
        pos_ = e;
        next();
        return list({S().regex, text(s_.substr(from, i - from)), text(s_.substr(i + 1, e - i - 1))});
    }
    [[nodiscard]] Value one(Value head) {   // a word that is all there is to it
        next();
        return el::list1(head);
    }
    [[nodiscard]] Value primary() {
        const Symbols& y = S();
        const Value v = tv_;
        switch (tk_) {
            case Kind::num: next(); return list({y.num, v});
            case Kind::str: next(); return list({y.str, v});
            case Kind::bigint: next(); return list({y.bigint, v});
            case Kind::tmpl: return templ();
            case Kind::punc:
                switch (p_) {
                    case p_lparen: return paren(std::nullopt);
                    case p_lbracket: return array();
                    case p_lbrace: return object();
                    case p_div: case p_div_eq: return regexp();
                    case p_at: decorators(); return klass(no_name);
                    default: fail("Unexpected token " + shown());
                }
            case Kind::eof: fail("Unexpected end of input");
            case Kind::id: break;
            default: fail("Unexpected " + shown());
        }
        if (!esc_ && reserved(v)) {
            if (v == y.function) return function(false, std::nullopt, no_name);
            if (v == y.this_) return one(y.this_);
            if (v == y.null) return one(y.null);
            if (v == y.true_) return one(y.true_);
            if (v == y.false_) return one(y.false_);
            if (v == y.class_) return klass(no_name);
            if (v == y.new_) return fresh();
            if (v == y.super) return one(y.super);
            if (v == y.import) {
                next();
                if (eat(p_dot)) return one(y.importmeta);
                need(p_lparen);
                return list({y.importcall, nth(arguments(), 0)});
            }
            fail("Unexpected word " + shown());
        }
        const std::size_t start = ts_;
        if (v == y.async && !esc_) {
            const Peek a = peek();
            if (!a.nl) {
                if (a.kind == Kind::id && a.v == y.function) {
                    next();
                    return function(true, start, no_name);
                }
                if (a.kind == Kind::id && !reserved(a.v)) {   // async x => ...
                    next();
                    const Value p = list({y.id, ident()});
                    if (!is(p_arrow)) fail("Unexpected name");
                    return arrow_function(el::list1(p), true, start);
                }
                if (a.p == p_lparen) {
                    next();
                    return paren(start);
                }
            }
        }
        next();
        const Value id = list({y.id, v});
        return is(p_arrow) && !nl_ ? arrow_function(el::list1(id), false, start) : id;
    }
    void decorators() {
        while (eat(p_at)) (void)postfix(primary(), true);
    }
    [[nodiscard]] Value paren(std::optional<std::size_t> async) {
        const std::size_t start = async.value_or(ts_);
        std::vector<Value> items;
        bool rest = false, trailing = false;
        {
            const Let in(noin_, false);
            next();
            while (!is(p_rparen)) {
                trailing = false;
                if (eat(p_dots)) {
                    items.push_back(list({S().spread, assign()}));
                    rest = true;
                } else items.push_back(assign());
                if (!is(p_rparen)) {
                    need(p_comma);
                    trailing = true;
                }
            }
            next();
            arrow_ = Qnil;
            if (is(p_arrow) && !nl_) {
                List params;
                for (const Value e : items) params.add(head(e, S().spread) ? list({S().prest, pattern(nth(e, 1))}) : pattern(e));
                return arrow_function(params.head, async.has_value(), start);
            }
        }
        if (async) {
            List all;
            for (const Value e : items) all.add(e);
            return list({S().call, list({S().id, S().async}), all.head, Qnil});
        }
        if (items.empty() || rest || trailing) fail("Unexpected token )");
        if (items.size() == 1) return items[0];
        List all;
        all.add(S().seq);
        for (const Value e : items) all.add(e);
        return all.head;
    }
    [[nodiscard]] Value arrow_function(Value params, bool async, std::size_t start) {
        next();   // =>
        const Let a(async_, async);
        const Let g(gen_, false);
        Value inside = Qnil;
        if (is(p_lbrace)) {
            const Let in(noin_, false);
            inside = body();
        } else inside = el::list1(list({S().return_, assign()}));
        return arrow_ = list({S().func, Qnil, params, inside,
                              list({S().k_arrow, Qt, S().k_async, el::boolv(async), S().k_beg, place(start), S().k_end, place(last_)})});
    }
    [[nodiscard]] Value body() {
        need(p_lbrace);
        List all;
        while (!is(p_rbrace)) all.add(statement());
        next();
        return all.head;
    }
    [[nodiscard]] Value params() {
        need(p_lparen);
        List all;
        while (!is(p_rparen)) {
            all.add(eat(p_dots) ? list({S().prest, binding()}) : binding_default());
            if (!is(p_rparen)) need(p_comma);
        }
        next();
        return all.head;
    }
    enum Named { no_name, must, may };   // is it a declaration, that must have a name?
    [[nodiscard]] Value function(bool async, std::optional<std::size_t> from, Named declared) {
        const std::size_t start = from.value_or(ts_);
        next();
        const bool gen = eat(p_mul);
        Value name = Qnil;
        if (tk_ == Kind::id) {
            name = tv_;
            next();
        }
        if (declared == must && el::nilp(name)) fail("A function's name was expected");
        return function_rest(name, async, gen, start, false);
    }
    [[nodiscard]] Value function_rest(Value name, bool async, bool gen, std::size_t start, bool method) {
        const Let a(async_, async);
        const Let g(gen_, gen);
        const Let in(noin_, false);
        const Value ps = params(), inside = body();
        arrow_ = Qnil;
        Value props = list({S().k_async, el::boolv(async), S().k_gen, el::boolv(gen), S().k_beg, place(start), S().k_end, place(last_)});
        if (method) props = cons(S().k_method, cons(Qt, props));
        return list({S().func, name, ps, inside, props});
    }
    [[nodiscard]] Value array() {
        next();
        const Let in(noin_, false);
        List all;
        while (!is(p_rbracket)) {
            if (eat(p_comma)) {
                all.add(Qnil);
                continue;
            }
            all.add(eat(p_dots) ? list({S().spread, assign()}) : assign());
            if (!is(p_rbracket)) need(p_comma);
        }
        next();
        arrow_ = Qnil;
        return list({S().array, all.head});
    }
    [[nodiscard]] Value key() {
        Value k = Qnil;
        switch (tk_) {
            case Kind::id: k = list({S().str, name_string()}); break;
            case Kind::str: k = list({S().str, tv_}); break;
            case Kind::num: case Kind::bigint: k = list({S().num, tv_}); break;
            case Kind::priv: k = list({S().privname, tv_}); break;
            default: {
                need(p_lbracket);
                Value e = Qnil;
                {
                    const Let in(noin_, false);
                    e = assign();
                }
                need(p_rbracket);
                arrow_ = Qnil;
                return list({S().computed, e});
            }
        }
        next();
        return k;
    }
    [[nodiscard]] static bool names_key(const Peek& a) {
        return a.kind == Kind::id || a.kind == Kind::str || a.kind == Kind::num || a.kind == Kind::bigint || a.kind == Kind::priv || a.p == p_lbracket;
    }
    [[nodiscard]] Value object() {
        next();
        const Let in(noin_, false);
        List all;
        while (!is(p_rbrace)) {
            all.add(property());
            if (!is(p_rbrace)) need(p_comma);
        }
        next();
        arrow_ = Qnil;
        return list({S().object, all.head});
    }
    [[nodiscard]] Value property() {
        const Symbols& y = S();
        const std::size_t start = ts_;
        if (eat(p_dots)) return list({y.spread, assign()});
        if ((word(y.get) || word(y.set)) && names_key(peek())) {
            const Value kind = tv_;
            next();
            const Value k = key();
            return list({kind, k, function_rest(Qnil, false, false, start, true)});
        }
        bool async = false;
        if (word(y.async)) {
            const Peek a = peek();
            if (!a.nl && (names_key(a) || a.p == p_mul)) {
                next();
                async = true;
            }
        }
        const bool gen = eat(p_mul);
        const Value name = tk_ == Kind::id ? tv_ : Qnil;
        const Value k = key();
        if (async || gen || is(p_lparen)) return list({y.prop, k, function_rest(Qnil, async, gen, start, true)});
        if (eat(p_colon)) return list({y.prop, k, assign()});
        if (!el::nilp(name) && is(p_eq)) {
            next();
            return list({y.cover, name, assign()});
        }
        if (!el::nilp(name)) return list({y.prop, k, list({y.id, name})});
        fail("Unexpected token " + shown() + " in an object");
    }
    [[nodiscard]] Value fresh() {   // new
        next();
        if (eat(p_dot)) return one(S().newtarget);
        const Value f = postfix(word(S().new_) ? fresh() : primary(), false);
        return list({S().new_, f, eat(p_lparen) ? arguments() : Qnil});
    }
    [[nodiscard]] Value klass(Named declared) {
        const std::size_t start = ts_;
        Value name = Qnil, super = Qnil;
        next();
        if (tk_ == Kind::id && !word(S().extends)) name = ident();
        if (declared == must && el::nilp(name)) fail("A class's name was expected");
        if (eat_word(S().extends)) super = postfix(primary(), true);
        need(p_lbrace);
        List all;
        while (!is(p_rbrace))
            if (!eat(p_semi)) all.add(member());
        next();
        arrow_ = Qnil;
        return list({S().class_, name, super, all.head, cons(place(start), place(last_))});
    }
    [[nodiscard]] Value member() {
        const Symbols& y = S();
        decorators();
        const std::size_t start = ts_;
        bool stat = false, async = false;
        Value kind = Qnil;
        if (word(y.static_)) {
            const Peek a = peek();
            if (names_key(a) || a.p == p_lbrace || a.p == p_mul) {
                next();
                stat = true;
            }
        }
        if (stat && is(p_lbrace)) {
            const Let a(async_, false);
            const Let g(gen_, false);
            const Value inside = body();
            return list({y.block, Qt, Qnil, list({y.func, Qnil, Qnil, inside, list({y.k_method, Qt})})});
        }
        if ((word(y.get) || word(y.set)) && names_key(peek())) {
            kind = tv_;
            next();
        }
        if (el::nilp(kind) && word(y.async)) {
            const Peek a = peek();
            if (!a.nl && (names_key(a) || a.p == p_mul)) {
                next();
                async = true;
            }
        }
        const bool gen = eat(p_mul);
        const Value k = key();
        if (is(p_lparen)) return list({el::nilp(kind) ? y.method : kind, el::boolv(stat), k, function_rest(Qnil, async, gen, start, true)});
        Value v = Qnil;
        if (eat(p_eq)) {
            const Let a(async_, false);
            const Let g(gen_, false);
            v = assign();
        }
        semicolon();
        return list({y.field, el::boolv(stat), k, v});
    }

    // ── patterns ────────────────────────────────────────────────────────
    [[nodiscard]] Value pattern(Value e) {
        const Deep deep(*this);
        const Symbols& y = S();
        if (target(e) || head(e, y.parr) || head(e, y.pobj) || head(e, y.pdef)) return e;
        if (head(e, y.assign) && nth(e, 1) == punc_symbol(p_eq)) return list({y.pdef, nth(e, 2), nth(e, 3)});
        if (head(e, y.array)) {
            List all;
            for (Value l = nth(e, 1); el::consp(l); l = el::XCDR(l)) {
                const Value x = el::XCAR(l);
                all.add(el::nilp(x) ? Qnil : head(x, y.spread) ? list({y.prest, pattern(nth(x, 1))}) : pattern(x));
            }
            return list({y.parr, all.head});
        }
        if (head(e, y.object)) {
            List props;
            Value rest = Qnil;
            for (Value l = nth(e, 1); el::consp(l); l = el::XCDR(l)) {
                const Value x = el::XCAR(l);
                if (head(x, y.prop)) props.add(list({nth(x, 1), pattern(nth(x, 2))}));
                else if (head(x, y.cover)) props.add(list({list({y.str, el::xsymbol(nth(x, 1))->name}), list({y.pdef, list({y.id, nth(x, 1)}), nth(x, 2)})}));
                else if (head(x, y.spread)) rest = pattern(nth(x, 1));
                else fail("Invalid destructuring target");
            }
            return list({y.pobj, props.head, rest});
        }
        fail("Invalid left-hand side in assignment");
    }
    [[nodiscard]] Value binding() {
        if (is(p_lbracket)) return pattern(array());
        if (is(p_lbrace)) return pattern(object());
        return list({S().id, ident()});
    }
    [[nodiscard]] Value binding_default() {
        const Value b = binding();
        if (!eat(p_eq)) return b;
        const Let in(noin_, false);
        return list({S().pdef, b, assign()});
    }

    // ── statements ──────────────────────────────────────────────────────
    [[nodiscard]] Value declarations(Value kind) {
        List all;
        do {
            const Value b = binding();
            all.add(list({b, eat(p_eq) ? assign() : Qnil}));
        } while (eat(p_comma));
        return list({S().var, kind, all.head});
    }
    [[nodiscard]] bool declares_let() {
        if (!word(S().let)) return false;
        const Peek a = peek();
        // (`let of = 1` declares `of`: only `in` and `instanceof` make `let` a name there)
        return a.kind == Kind::id ? a.v != S().in && a.v != S().instanceof : a.p == p_lbracket || a.p == p_lbrace;
    }
    [[nodiscard]] Value condition() {
        need(p_lparen);
        const Value e = expression();
        need(p_rparen);
        return e;
    }
    [[nodiscard]] Value expression_statement() {
        const Value e = expression();
        semicolon();
        return list({S().expr, e});
    }
    [[nodiscard]] Value block() { return cons(S().block, body()); }
    [[nodiscard]] Value statement() {
        const Deep deep(*this);
        const Symbols& y = S();
        arrow_ = Qnil;
        if (tk_ == Kind::punc) {
            if (is(p_lbrace)) return block();
            if (is(p_semi)) return one(y.empty);
            if (is(p_at)) {
                decorators();
                return statement();
            }
            return expression_statement();
        }
        if (tk_ != Kind::id || esc_) return expression_statement();
        const Value w = tv_;
        if (w == y.let) {
            if (declares_let()) {
                next();
                const Value d = declarations(y.let);
                semicolon();
                return d;
            }
        } else if (w == y.async) {
            const Peek a = peek();
            if (!a.nl && a.kind == Kind::id && a.v == y.function) {
                const std::size_t start = ts_;
                next();
                return list({y.fdecl, function(true, start, must)});
            }
        }
        if (!reserved(w)) {
            if (const Peek a = labelled(); a.p == p_colon) {
                const Value l = ident();
                next();
                return list({y.label, l, statement()});
            }
            return expression_statement();
        }
        if (w == y.var || w == y.const_) {
            next();
            const Value d = declarations(w);
            semicolon();
            return d;
        }
        if (w == y.function) return list({y.fdecl, function(false, std::nullopt, must)});
        if (w == y.class_) return list({y.cdecl, klass(must)});
        if (w == y.if_) {
            next();
            const Value c = condition(), a = statement();
            return list({y.if_, c, a, eat_word(y.else_) ? statement() : Qnil});
        }
        if (w == y.for_) return loop();
        if (w == y.while_) {
            next();
            const Value c = condition();
            return list({y.while_, c, statement()});
        }
        if (w == y.do_) {
            next();
            const Value b = statement();
            if (!eat_word(y.while_)) fail("`while' was expected");
            const Value c = condition();
            eat(p_semi);
            return list({y.dowhile, b, c});
        }
        if (w == y.return_) {
            next();
            const Value e = nl_ || is(p_semi) || is(p_rbrace) || tk_ == Kind::eof ? Qnil : expression();
            semicolon();
            return list({y.return_, e});
        }
        if (w == y.break_ || w == y.continue_) {
            next();
            const Value l = !nl_ && tk_ == Kind::id ? ident() : Qnil;
            semicolon();
            return list({w, l});
        }
        if (w == y.throw_) {
            next();
            const Value e = expression();
            semicolon();
            return list({y.throw_, e});
        }
        if (w == y.try_) {
            next();
            const Value b = block();
            Value param = Qnil, handler = Qnil, last = Qnil;
            if (eat_word(y.catch_)) {
                if (eat(p_lparen)) {
                    param = binding();
                    need(p_rparen);
                }
                handler = block();
            }
            if (eat_word(y.finally)) last = block();
            if (el::nilp(handler) && el::nilp(last)) fail("`catch' or `finally' was expected");
            return list({y.try_, b, param, handler, last});
        }
        if (w == y.switch_) {
            next();
            const Value e = condition();
            List cases;
            need(p_lbrace);
            while (!is(p_rbrace)) {
                Value test = y.default_;
                if (!eat_word(y.default_)) {
                    if (!eat_word(y.case_)) fail("`case' was expected");
                    test = expression();
                }
                need(p_colon);
                List inside;
                while (!is(p_rbrace) && !word(y.case_) && !word(y.default_)) inside.add(statement());
                cases.add(cons(test, inside.head));
            }
            next();
            return list({y.switch_, e, cases.head});
        }
        if (w == y.debugger) {
            next();
            semicolon();
            return el::list1(y.empty);
        }
        if (w == y.with) {
            std::string n = std::to_string(index(ts_));
            n = "%with" + std::string(n.size() < 9 ? 9 - n.size() : 0, '0') + n;
            next();
            const Value e = condition();
            return list({y.with, e, statement(), el::intern(n)});
        }
        if (w == y.import) {
            if (const Peek a = peek(); a.p != p_lparen && a.p != p_dot) return import();
        } else if (w == y.export_) return export_();
        return expression_statement();
    }
    /// What comes after this word, when that is a colon (which is all that is asked).
    [[nodiscard]] Peek labelled() {
        std::size_t i = pos_;
        while (i < n_ && (byte(i) == ' ' || byte(i) == '\t' || byte(i) == '\n' || byte(i) == '\r')) ++i;
        if (at(i) == ':') return {Kind::punc, p_colon, Qnil, false};
        return at(i) == '/' ? peek() : Peek{};
    }
    [[nodiscard]] Value loop() {
        const Symbols& y = S();
        next();
        const bool await = async_ && eat_word(y.await);
        Value kind = Qnil, init = Qnil;
        need(p_lparen);
        {
            const Let in(noin_, true);
            if (!is(p_semi)) {
                if (word(y.var) || word(y.const_) || declares_let()) {
                    kind = tv_;
                    next();
                    init = declarations(kind);
                } else init = expression();
            }
        }
        const auto to = [&] { return el::nilp(kind) ? pattern(init) : nth(nth(nth(init, 2), 0), 0); };
        if (eat_word(y.of)) {
            const Value t = to(), e = assign();
            need(p_rparen);
            return list({y.forof, kind, t, e, statement(), el::boolv(await)});
        }
        if (eat_word(y.in)) {
            const Value t = to(), e = expression();
            need(p_rparen);
            return list({y.forin, kind, t, e, statement()});
        }
        need(p_semi);
        const Value test = is(p_semi) ? Qnil : expression();
        need(p_semi);
        const Value step = is(p_rparen) ? Qnil : expression();
        need(p_rparen);
        return list({y.for_, !el::nilp(kind) || el::nilp(init) ? init : list({y.expr, init}), test, step, statement()});
    }

    // ── modules ─────────────────────────────────────────────────────────
    void specifiers(List& all) {
        need(p_lbrace);
        while (!is(p_rbrace)) {
            const Value a = nth(key(), 1), b = eat_word(S().as) ? nth(key(), 1) : a;
            all.add(list({a, b}));
            if (!is(p_rbrace)) need(p_comma);
        }
        next();
    }
    [[nodiscard]] Value from() {
        if (!eat_word(S().from)) fail("`from' was expected");
        if (tk_ != Kind::str) fail("A module's name was expected");
        const Value m = tv_;
        next();
        if (eat_word(S().with)) (void)object();
        return m;
    }
    [[nodiscard]] Value import() {
        next();
        if (tk_ == Kind::str) {
            const Value m = tv_;
            next();
            semicolon();
            return list({S().import, m, Qnil});
        }
        List all;
        if (tk_ == Kind::id) {
            all.add(list({text("default"), el::xsymbol(ident())->name}));
            eat(p_comma);
        }
        if (eat(p_mul)) {
            eat_word(S().as);
            all.add(list({punc_symbol(p_mul), el::xsymbol(ident())->name}));
        } else if (is(p_lbrace)) specifiers(all);
        const Value m = from();
        semicolon();
        return list({S().import, m, all.head});
    }
    void pattern_names(Value p, List& out) {
        const Symbols& y = S();
        if (head(p, y.id)) {
            const Value n = el::xsymbol(nth(p, 1))->name;
            out.add(list({n, n}));
        } else if (head(p, y.pdef) || head(p, y.prest)) pattern_names(nth(p, 1), out);
        else if (head(p, y.parr))
            for (Value l = nth(p, 1); el::consp(l); l = el::XCDR(l)) pattern_names(el::XCAR(l), out);
        else if (head(p, y.pobj)) {
            for (Value l = nth(p, 1); el::consp(l); l = el::XCDR(l)) pattern_names(nth(el::XCAR(l), 1), out);
            pattern_names(nth(p, 2), out);
        }
    }
    [[nodiscard]] Value export_() {
        const Symbols& y = S();
        next();
        if (eat_word(y.default_)) {
            if (word(y.function)) return list({y.exportdefault, function(false, std::nullopt, may)});
            if (word(y.async)) {
                const Peek a = peek();
                if (a.kind == Kind::id && a.v == y.function) {
                    const std::size_t start = ts_;
                    next();
                    return list({y.exportdefault, function(true, start, may)});
                }
            }
            if (word(y.class_)) return list({y.exportdefault, klass(may)});
            const Value e = assign();
            semicolon();
            return list({y.exportdefault, e});
        }
        if (eat(p_mul)) {
            const Value as = eat_word(y.as) ? nth(key(), 1) : Qnil;
            const Value m = from();
            semicolon();
            return list({y.exportfrom, m, el::list1(list({punc_symbol(p_mul), as}))});
        }
        List names;
        if (is(p_lbrace)) {
            specifiers(names);
            if (word(y.from)) {
                const Value m = from();
                semicolon();
                return list({y.exportfrom, m, names.head});
            }
            semicolon();
            return list({y.export_, names.head, Qnil});
        }
        const Value s = statement();
        if (head(s, y.var))
            for (Value l = nth(s, 2); el::consp(l); l = el::XCDR(l)) pattern_names(nth(el::XCAR(l), 0), names);
        else if (head(s, y.fdecl) || head(s, y.cdecl)) {
            const Value n = el::xsymbol(nth(nth(s, 1), 1))->name;
            names.add(list({n, n}));
        } else fail("Unexpected export");
        return list({y.export_, names.head, s});
    }
};

} // namespace

Value parse_js(std::string_view utf8, bool ascii, bool module) { return Parser(utf8, ascii).program(module); }

} // namespace eemacs::elisp
