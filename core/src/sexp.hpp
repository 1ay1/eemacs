#pragma once
// eemacs::core (private) — a small Emacs Lisp reader: lists, vectors,
// symbols, numbers, strings, comments and quote prefixes. Enough to read
// custom.el and to scan init.el for settings; not an evaluator. Every datum
// keeps its source span and line, so a value can be shown and re-written
// exactly as the user wrote it.

#include <cstddef>
#include <string_view>
#include <vector>

namespace eemacs::core::sexp {

struct Datum {
    enum class Kind { list, atom, string } kind = Kind::atom;
    std::string_view   text;    // atoms: the symbol / number
    std::vector<Datum> kids;    // lists ('x reads as (quote x))
    std::size_t        begin = 0, end = 0;   // source span
    int                line = 1;

    [[nodiscard]] bool is_atom(std::string_view s) const noexcept { return kind == Kind::atom && text == s; }
    [[nodiscard]] std::string_view head() const noexcept {
        return kind == Kind::list && !kids.empty() && kids[0].kind == Kind::atom ? kids[0].text : std::string_view{};
    }
    /// (quote X) → &X, else nullptr.
    [[nodiscard]] const Datum* quoted() const noexcept {
        return head() == "quote" && kids.size() == 2 ? &kids[1] : nullptr;
    }
};

class Reader {
public:
    explicit Reader(std::string_view src) : s_(src) {}

    /// Every top-level datum; stops quietly at unbalanced input.
    [[nodiscard]] std::vector<Datum> read_all() {
        std::vector<Datum> out;
        while (true) {
            skip();
            if (i_ >= s_.size() || s_[i_] == ')' || s_[i_] == ']') break;
            out.push_back(read());
        }
        return out;
    }

    [[nodiscard]] std::string_view source(const Datum& d) const noexcept { return s_.substr(d.begin, d.end - d.begin); }

private:
    std::string_view s_;
    std::size_t      i_ = 0;
    int              line_ = 1;

    void bump() {
        if (s_[i_] == '\n') ++line_;
        ++i_;
    }
    void skip() {
        while (i_ < s_.size()) {
            const char c = s_[i_];
            if (c == ';') { while (i_ < s_.size() && s_[i_] != '\n') ++i_; }
            else if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') bump();
            else break;
        }
    }
    [[nodiscard]] static bool delimiter(char c) noexcept {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '(' || c == ')' || c == '[' || c == ']' ||
               c == '"' || c == ';' || c == '\'';
    }

    Datum read() {
        skip();
        Datum d;
        d.begin = i_;
        d.line = line_;
        if (i_ >= s_.size()) { d.end = i_; return d; }
        const char c = s_[i_];
        if (c == '(' || c == '[') {
            const char close = c == '(' ? ')' : ']';
            d.kind = Datum::Kind::list;
            bump();
            while (true) {
                skip();
                if (i_ >= s_.size()) break;
                if (s_[i_] == close) { bump(); break; }
                if (s_[i_] == ')' || s_[i_] == ']') { bump(); break; }   // mismatched: close anyway
                d.kids.push_back(read());
            }
        } else if (c == '\'' || c == '`' || c == ',' || (c == '#' && i_ + 1 < s_.size() && s_[i_ + 1] == '\'')) {
            // 'x  `x  ,x  #'x  → (quote x)
            i_ += c == '#' ? 2 : (c == ',' && i_ + 1 < s_.size() && s_[i_ + 1] == '@' ? 2 : 1);
            d.kind = Datum::Kind::list;
            Datum q;
            q.text = "quote";
            q.begin = d.begin;
            q.end = i_;
            q.line = d.line;
            d.kids.push_back(q);
            d.kids.push_back(read());
        } else if (c == '"') {
            d.kind = Datum::Kind::string;
            bump();
            while (i_ < s_.size() && s_[i_] != '"') {
                if (s_[i_] == '\\' && i_ + 1 < s_.size()) bump();
                bump();
            }
            if (i_ < s_.size()) bump();
            d.text = s_.substr(d.begin + 1, i_ > d.begin + 1 ? i_ - d.begin - 2 : 0);
        } else {
            while (i_ < s_.size() && !delimiter(s_[i_])) {
                if (s_[i_] == '\\' && i_ + 1 < s_.size()) ++i_;
                ++i_;
            }
            if (i_ == d.begin) ++i_;   // a stray character: consume it
            d.text = s_.substr(d.begin, i_ - d.begin);
        }
        d.end = i_;
        return d;
    }
};

} // namespace eemacs::core::sexp
