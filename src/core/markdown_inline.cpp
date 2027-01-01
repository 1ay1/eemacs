// eemacs::core — markdown_tree.hpp: a block's text into spans.
//
// The specification's delimiter stack (its appendix, "Phase 2"): marks that
// may open or close emphasis wait in a list, brackets in another, and each
// closing one looks back for what it closes.

#include <algorithm>
#include <array>
#include <cctype>
#include <utility>

#include "markdown_tree.hpp"

#include <maya/widget/xibe/markdown/engine/cm_util.hpp>

namespace eemacs::core::markdown::tree {

namespace {

namespace cm = maya::md_detail::engine;
using K = Inline::Kind;
using List = std::list<Inline>;

constexpr struct { std::string_view name, is; } kEmoji[] = {
#include "emoji.inc"
};

[[nodiscard]] bool space(char c) noexcept { return c == ' ' || c == '\t' || c == '\n'; }
[[nodiscard]] bool punct(char c) noexcept { return std::ispunct(static_cast<unsigned char>(c)) != 0; }
[[nodiscard]] bool alnum(char c) noexcept { return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }
[[nodiscard]] bool letter(char c) noexcept { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

/// What a link's address or title says: \ and & read.
[[nodiscard]] std::string said(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        if (s[i] == '\\' && i + 1 < s.size() && punct(s[i + 1])) { out += s[i + 1]; i += 2; continue; }
        if (s[i] == '&')
            if (const auto n = cm::decode_entity(s, i, out)) { i += n; continue; }
        out += s[i++];
    }
    return out;
}

/// Spaces, with at most one line's end in them, from `i`.
void gap(std::string_view s, std::size_t& i) {
    for (bool line = false; i < s.size() && space(s[i]); ++i)
        if (s[i] == '\n') { if (line) return; line = true; }
}
/// <where> or where, from `i`; false when there is none.
[[nodiscard]] bool address(std::string_view s, std::size_t& i, std::string& out) {
    if (i < s.size() && s[i] == '<') {
        for (std::size_t k = i + 1; k < s.size(); ++k) {
            if (s[k] == '\\') { ++k; continue; }
            if (s[k] == '\n' || s[k] == '<') return false;
            if (s[k] == '>') {
                out = said(s.substr(i + 1, k - i - 1));
                i = k + 1;
                return true;
            }
        }
        return false;
    }
    const auto from = i;
    int open = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '\\' && i + 1 < s.size() && punct(s[i + 1])) { ++i; continue; }
        if (static_cast<unsigned char>(c) <= 0x20 || c == 0x7f) break;
        if (c == '(' && ++open > 32) return false;
        if (c == ')' && --open < 0) break;
    }
    if (open > 0) return false;
    out = said(s.substr(from, i - from));
    return i > from;
}
/// "title", 'title' or (title), from `i`; false when there is none.
[[nodiscard]] bool title(std::string_view s, std::size_t& i, std::string& out) {
    if (i >= s.size() || (s[i] != '"' && s[i] != '\'' && s[i] != '(')) return false;
    const char end = s[i] == '(' ? ')' : s[i];
    for (std::size_t k = i + 1; k < s.size(); ++k) {
        if (s[k] == '\\') { ++k; continue; }
        if (s[k] == end) {
            out = said(s.substr(i + 1, k - i - 1));
            i = k + 1;
            return true;
        }
        if (end == ')' && s[k] == '(') return false;
        if (s[k] == '\n' && k + 1 < s.size() && s[k + 1] == '\n') return false;
    }
    return false;
}
/// [label] from `i` (at its bracket): what is in it, past it; false when it isn't one.
[[nodiscard]] bool label(std::string_view s, std::size_t& i, std::string_view& out) {
    if (i >= s.size() || s[i] != '[') return false;
    for (std::size_t k = i + 1; k < s.size() && k - i <= 1000; ++k) {
        if (s[k] == '\\') { ++k; continue; }
        if (s[k] == '[') return false;
        if (s[k] == ']') {
            out = s.substr(i + 1, k - i - 1);
            i = k + 1;
            return true;
        }
    }
    return false;
}

/// How long the HTML tag at the start of `s` is; 0: it isn't one.
[[nodiscard]] std::size_t tag(std::string_view s) {
    if (s.size() < 3 || s[0] != '<') return 0;
    const auto past = [&](std::string_view end, std::size_t from) { const auto e = s.find(end, from); return e == std::string_view::npos ? 0 : e + end.size(); };
    if (s.starts_with("<!-->")) return 5;
    if (s.starts_with("<!--->")) return 6;
    if (s.starts_with("<!--")) return past("-->", 4);
    if (s.starts_with("<?")) return past("?>", 2);
    if (s.starts_with("<![CDATA[")) return past("]]>", 9);
    if (s[1] == '!') return letter(s[2]) ? past(">", 2) : 0;
    std::size_t i = 1;
    const bool close = s[1] == '/';
    if (close) ++i;
    if (i >= s.size() || !letter(s[i])) return 0;
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
    while (i < s.size() && (word(s[i]) || s[i] == '-')) ++i;
    const auto spaces = [&] { const auto was = i; while (i < s.size() && space(s[i])) ++i; return i > was; };
    if (close) { (void)spaces(); return i < s.size() && s[i] == '>' ? i + 1 : 0; }
    for (bool room = spaces(); i < s.size() && room && (letter(s[i]) || s[i] == '_' || s[i] == ':');) {
        while (i < s.size() && (word(s[i]) || std::string_view("_.:-").contains(s[i]))) ++i;
        const auto name_end = i;
        room = spaces();
        if (i < s.size() && s[i] == '=') {
            ++i;
            (void)spaces();
            if (i >= s.size()) return 0;
            if (s[i] == '"' || s[i] == '\'') {
                const auto e = s.find(s[i], i + 1);
                if (e == std::string_view::npos) return 0;
                i = e + 1;
            } else {
                const auto was = i;
                while (i < s.size() && !space(s[i]) && !std::string_view("\"'=<>`").contains(s[i])) ++i;
                if (i == was) return 0;
            }
            room = spaces();
        } else if (!room) i = name_end;
    }
    if (i < s.size() && s[i] == '/') ++i;
    return i < s.size() && s[i] == '>' ? i + 1 : 0;
}

class Reader {
public:
    Reader(std::string_view s, const Tree& t, const std::map<std::string, Node*>& notes, Options o) : s_(s), tree_(t), notes_(notes), github_(o.github) {}

    [[nodiscard]] List read() {
        while (i_ < s_.size()) step();
        flush();
        emphasis(-1);
        join(out_);
        if (github_) mails(out_);
        return std::move(out_);
    }

private:
    struct Mark { List::iterator at; char c; int count, was; bool opens, closes; int prev, next; };
    struct Bracket { List::iterator at; std::size_t from; bool image, live; int marks; };

    std::string_view s_;
    const Tree& tree_;
    const std::map<std::string, Node*>& notes_;
    bool github_;
    std::size_t i_ = 0;
    std::string text_;            // plain letters not yet a span
    List out_;
    std::vector<Mark> marks_;
    int last_ = -1;               // the last mark still waiting
    std::vector<Bracket> brackets_;
    std::map<std::size_t, std::size_t> no_code_;   // runs of ` of this length: none after this place

    void flush() { if (!text_.empty()) out_.push_back({.text = std::exchange(text_, {})}); }
    Inline& put(Inline x) { flush(); out_.push_back(std::move(x)); return out_.back(); }

    void step() {
        const char c = s_[i_];
        const auto rest = s_.substr(i_);
        switch (c) {
            case '\n': {
                const bool hard = text_.ends_with("  ");
                while (!text_.empty() && text_.back() == ' ') text_.pop_back();
                put({.kind = hard ? K::hard : K::soft});
                ++i_;
                while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t')) ++i_;
                return;
            }
            case '\\':
                if (github_ && rest.size() > 3 && (rest[1] == '(' || rest[1] == '[') && tex_brackets(rest)) return;
                if (rest.size() > 1 && rest[1] == '\n') {
                    put({.kind = K::hard});
                    i_ += 2;
                    while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t')) ++i_;
                    return;
                }
                if (rest.size() > 1 && punct(rest[1])) { text_ += rest[1]; i_ += 2; return; }
                break;
            case '&':
                if (const auto n = cm::decode_entity(s_, i_, text_)) { i_ += n; return; }
                break;
            case '`': if (code(rest)) return; break;
            case '$': if (github_ && math(rest)) return; break;
            case '<': if (angle(rest)) return; break;
            case '*': case '_': delimiters(c); return;
            case '~': case '=': if (github_) { delimiters(c); return; } break;
            case '!':
                if (rest.size() > 1 && rest[1] == '[' && !(github_ && note_at(rest.substr(1)))) { bracket(true); return; }
                break;
            case '[':
                if (github_ && note(rest)) return;
                bracket(false);
                return;
            case ']': close_bracket(); return;
            case ':':
                if (github_)
                    if (const auto e = rest.find(':', 1); e != std::string_view::npos && e > 1 && e < 50)
                        if (const auto is = emoji(rest.substr(1, e - 1)); !is.empty()) { text_ += is; i_ += e + 1; return; }
                break;
            case 'h': case 'w': case 'f': if (github_ && bare(rest)) return; break;
            default: break;
        }
        text_ += c;
        ++i_;
    }

    // ── code, maths, <...> ──
    bool code(std::string_view rest) {
        const std::size_t n = std::min(rest.find_first_not_of('`'), rest.size());
        const auto none = no_code_.find(n);
        if (none == no_code_.end() || i_ < none->second)
            for (std::size_t k = n; (k = rest.find('`', k)) != std::string_view::npos;) {
                std::size_t m = 0;
                while (k + m < rest.size() && rest[k + m] == '`') ++m;
                if (m == n) {
                    std::string in(rest.substr(n, k - n));
                    std::ranges::replace(in, '\n', ' ');
                    if (in.size() > 1 && in.front() == ' ' && in.back() == ' ' && in.find_first_not_of(' ') != std::string::npos) in = in.substr(1, in.size() - 2);
                    put({.kind = K::code, .text = std::move(in)});
                    i_ += k + m;
                    return true;
                }
                k += m;
            }
        no_code_[n] = 0;   // (looked to the end once: not again for this length)
        text_.append(n, '`');
        i_ += n;
        return true;
    }
    /// $x$, $$x$$ and $`x`$. A dollar beside a letter or a digit is money or a shell's name.
    bool math(std::string_view rest) {
        const bool two = rest.starts_with("$$"), tick = !two && rest.starts_with("$`");
        const std::size_t n = two || tick ? 2 : 1;
        if (rest.size() <= n || (i_ > 0 && !two && (alnum(s_[i_ - 1]) || s_[i_ - 1] == '$'))) return false;
        if (n == 1 && space(rest[1])) return false;
        const std::string_view end = two ? "$$" : tick ? "`$" : "$";
        for (std::size_t k = n; k < rest.size(); ++k) {
            if (rest[k] == '\\' && !tick) { ++k; continue; }
            if (!rest.substr(k).starts_with(end)) continue;
            const auto in = rest.substr(n, k - n);
            if (n == 1 && (space(rest[k - 1]) || (k + 1 < rest.size() && (alnum(rest[k + 1]) || rest[k + 1] == '$')))) return false;
            if (in.find_first_not_of(" \t\n") == std::string_view::npos) return false;
            put({.kind = K::math, .text = std::string(cm::strip(in)), .display = two});
            i_ += k + end.size();
            return true;
        }
        return false;
    }
    /// \(x\) and \[x\], when what is in them reads as maths: elsewhere they are brackets.
    bool tex_brackets(std::string_view rest) {
        const bool two = rest[1] == '[';
        const auto e = rest.find(two ? "\\]" : "\\)", 2);
        if (e == std::string_view::npos) return false;
        const auto in = rest.substr(2, e - 2);
        const auto body = cm::strip(in);
        if (std::ranges::none_of(body, alnum) || (body.find_first_of("\\^_=+") == std::string_view::npos && body.size() > 2)) return false;
        put({.kind = K::math, .text = std::string(body), .display = two});
        i_ += e + 2;
        return true;
    }
    bool angle(std::string_view rest) {
        if (const auto e = rest.find_first_of("<> \n", 1); e != std::string_view::npos && rest[e] == '>') {
            const auto in = rest.substr(1, e - 1);
            const auto colon = in.find(':');
            bool uri = colon != std::string_view::npos && colon >= 2 && colon <= 32 && letter(in[0]);
            for (std::size_t k = 0; uri && k < colon; ++k) uri = std::isalnum(static_cast<unsigned char>(in[k])) || std::string_view("+-.").contains(in[k]);
            if (uri || mail(in)) {
                Inline a{.kind = K::link, .dest = (uri ? "" : "mailto:") + std::string(in)};
                a.kids.push_back({.text = std::string(in)});
                put(std::move(a));
                i_ += e + 1;
                return true;
            }
        }
        if (const auto n = tag(rest)) {
            put({.kind = K::html, .text = std::string(rest.substr(0, n))});
            i_ += n;
            return true;
        }
        return false;
    }
    [[nodiscard]] static bool mail(std::string_view s) {
        const auto at = s.find('@');
        if (at == 0 || at == std::string_view::npos || at + 1 >= s.size()) return false;
        for (const char c : s.substr(0, at)) if (!std::isalnum(static_cast<unsigned char>(c)) && !std::string_view(".!#$%&'*+/=?^_`{|}~-").contains(c)) return false;
        auto host = s.substr(at + 1);
        while (true) {
            const auto dot = std::min(host.find('.'), host.size());
            const auto part = host.substr(0, dot);
            if (part.empty() || part.size() > 63 || part.front() == '-' || part.back() == '-') return false;
            for (const char c : part) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-') return false;
            if (dot == host.size()) return true;
            host.remove_prefix(dot + 1);
        }
    }
    /// An address on its own: https://..., www....
    bool bare(std::string_view rest) {
        const bool www = rest.starts_with("www.");
        if (!www && !rest.starts_with("http://") && !rest.starts_with("https://") && !rest.starts_with("ftp://")) return false;
        if (i_ > 0 && !space(s_[i_ - 1]) && !std::string_view("*_~(\"'>:").contains(s_[i_ - 1]) && !text_.ends_with('<')) return false;
        for (const auto& b : brackets_) if (b.live && !b.image && link_ahead(b)) return false;   // (words of a link already)
        const std::size_t from = www ? 0 : rest.find("//") + 2;
        std::size_t n = std::min(rest.find_first_of(" \t\n<"), rest.size());
        if (const auto e = rest.substr(0, n).find("&gt;"); e != std::string_view::npos) n = e;   // (a server's escaped <https://...>)
        if (const auto e = rest.substr(0, n).find("&lt;"); e != std::string_view::npos) n = e;
        const auto host = rest.substr(from, std::min(rest.find_first_of("/?#:", from), n) - from);
        if (host.empty() || !alnum(host[0]) || (!host.contains('.') && !host.starts_with("localhost"))) return false;
        while (n > from) {   // what ends the sentence is not the address's
            const char c = rest[n - 1];
            if (std::string_view("?!.,:*_~'\"").contains(c)) --n;
            else if (c == ')' && std::ranges::count(rest.substr(0, n), ')') > std::ranges::count(rest.substr(0, n), '(')) --n;
            else if (c == ';') {
                auto k = n - 1;
                while (k > from && std::isalnum(static_cast<unsigned char>(rest[k - 1]))) --k;
                if (k > from && rest[k - 1] == '&' && k < n - 1) n = k - 1; else --n;
            } else break;
        }
        const std::string to = said(rest.substr(0, n));
        Inline a{.kind = K::link, .dest = (www ? "http://" : "") + to};
        a.kids.push_back({.text = to});
        put(std::move(a));
        i_ += n;
        return true;
    }
    /// Is the bracket `b` closed as a link's further on?
    [[nodiscard]] bool link_ahead(const Bracket& b) const {
        int open = 1;
        for (std::size_t k = b.from; k < s_.size(); ++k) {
            if (s_[k] == '\\') { ++k; continue; }
            if (s_[k] == '[') ++open;
            else if (s_[k] == ']' && --open == 0) return k + 1 < s_.size() && (s_[k + 1] == '(' || s_[k + 1] == '[');
        }
        return false;
    }

    // ── [ ] ──
    /// Where the [^name] of a footnote there is ends, at the start of `rest`; 0: it isn't one.
    [[nodiscard]] std::size_t note_at(std::string_view rest) const {
        if (!rest.starts_with("[^")) return 0;
        const auto e = rest.find(']');
        if (e == std::string_view::npos || e < 3 || rest.substr(2, e - 2).contains('[')) return 0;
        return notes_.contains(cm::normalize_label(rest.substr(2, e - 2))) ? e : 0;
    }
    bool note(std::string_view rest) {
        const auto e = note_at(rest);
        if (e == 0) return false;
        put({.kind = K::note, .text = std::string(rest.substr(2, e - 2))});
        i_ += e + 1;
        return true;
    }
    void bracket(bool image) {
        put({.text = image ? "![" : "["});
        i_ += image ? 2 : 1;
        brackets_.push_back({std::prev(out_.end()), i_, image, true, last_});
    }
    void close_bracket() {
        ++i_;
        if (brackets_.empty()) { text_ += ']'; return; }
        const Bracket b = brackets_.back();
        if (!b.live) { brackets_.pop_back(); text_ += ']'; return; }
        std::string dest, name;
        std::size_t k = i_;
        bool found = false;
        if (k < s_.size() && s_[k] == '(') {   // (where "title")
            ++k;
            gap(s_, k);
            if (k < s_.size() && s_[k] == ')') found = true, ++k;
            else if (std::size_t was = k; address(s_, k, dest) || (k = was, false)) {
                was = k;
                gap(s_, k);
                if (k > was) (void)title(s_, k, name), gap(s_, k);
                if (k < s_.size() && s_[k] == ')') found = true, ++k;
            }
        }
        if (!found) {   // by name: [text][name], [name][], [name]
            dest.clear();
            name.clear();
            k = i_;
            std::string_view by;
            const bool second = label(s_, k, by);
            if (!second) k = i_;
            if (!second || by.empty()) {
                by = s_.substr(b.from, i_ - 1 - b.from);
                if (by.size() > 1000 || nested(by)) by = {};
            }
            if (by.find_first_not_of(" \t\n") != std::string_view::npos)
                if (const auto it = tree_.refs.find(cm::normalize_label(by)); it != tree_.refs.end()) found = true, dest = it->second.dest, name = it->second.title;
        }
        if (!found) { brackets_.pop_back(); text_ += ']'; return; }
        flush();
        emphasis(b.marks);
        Inline a{.kind = b.image ? K::image : K::link, .dest = std::move(dest), .title = std::move(name)};
        a.kids.splice(a.kids.end(), out_, std::next(b.at), out_.end());
        join(a.kids);
        out_.erase(b.at);
        if (fits(a)) out_.push_back(std::move(a)); else out_.splice(out_.end(), a.kids);
        i_ = k;
        brackets_.pop_back();
        if (!b.image)   // no link in a link
            for (auto& x : brackets_) if (!x.image) x.live = false;
    }
    [[nodiscard]] static bool nested(std::string_view s) {
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\\') { ++i; continue; }
            if (s[i] == '[') return true;
        }
        return false;
    }

    // ── emphasis ──
    void delimiters(char c) {
        const std::size_t n = std::min(s_.find_first_not_of(c, i_), s_.size()) - i_;
        const bool ours = c == '*' || c == '_' || (c == '~' && n <= 2) || (c == '=' && n == 2);
        if (!ours) { text_.append(n, c); i_ += n; return; }
        const char32_t before = i_ == 0 ? U'\n' : cm::decode_cp_before(s_, i_);
        std::size_t used = 0;
        const char32_t after = i_ + n >= s_.size() ? U'\n' : cm::decode_cp_at(s_, i_ + n, used);
        const bool bs = cm::is_unicode_whitespace_cp(before), as = cm::is_unicode_whitespace_cp(after);
        const bool bp = cm::is_unicode_punct_cp(before), ap = cm::is_unicode_punct_cp(after);
        const bool left = !as && (!ap || bs || bp), right = !bs && (!bp || as || ap);
        const bool words = c == '_' || c == '=';   // not inside a word: snake_case, a==b
        const bool opens = words ? left && (!right || bp) : left, closes = words ? right && (!left || ap) : right;
        put({.text = std::string(n, c)});
        i_ += n;
        if (!opens && !closes) return;
        const int me = static_cast<int>(marks_.size());
        marks_.push_back({std::prev(out_.end()), c, static_cast<int>(n), static_cast<int>(n), opens, closes, last_, -1});
        if (last_ >= 0) marks_[static_cast<std::size_t>(last_)].next = me;
        last_ = me;
    }
    Mark& mark(int k) { return marks_[static_cast<std::size_t>(k)]; }
    void forget(int k) {
        const Mark& m = mark(k);
        if (m.prev >= 0) mark(m.prev).next = m.next;
        if (m.next >= 0) mark(m.next).prev = m.prev; else last_ = m.prev;
    }
    /// The marks after `bottom` become emphasis, or stay the letters they are.
    void emphasis(int bottom) {
        std::map<std::tuple<char, bool, int>, int> none;   // below this, nothing opens for such a closer
        int closer = last_;
        if (closer == bottom) return;
        while (closer >= 0 && mark(closer).prev != bottom) closer = mark(closer).prev;
        while (closer >= 0) {
            if (!mark(closer).closes) { closer = mark(closer).next; continue; }
            const char c = mark(closer).c;
            const auto kind = std::tuple{c, mark(closer).opens, c == '*' || c == '_' ? mark(closer).was % 3 : mark(closer).was};
            const int floor = none.contains(kind) ? none[kind] : bottom;
            int opener = mark(closer).prev;
            bool found = false;
            for (; opener >= 0 && opener != bottom && opener != floor; opener = mark(opener).prev) {
                const Mark& o = mark(opener);
                if (o.c != c || !o.opens) continue;
                if (c == '~' || c == '=') { if (o.count == mark(closer).count) { found = true; break; } continue; }
                const bool odd = (o.closes || mark(closer).opens) && (o.was + mark(closer).was) % 3 == 0 && !(o.was % 3 == 0 && mark(closer).was % 3 == 0);
                if (!odd) { found = true; break; }
            }
            if (!found) {
                none[kind] = mark(closer).prev;
                const int next = mark(closer).next;
                if (!mark(closer).opens) forget(closer);
                closer = next;
                continue;
            }
            const int use = c == '~' || c == '=' ? mark(closer).count : mark(opener).count >= 2 && mark(closer).count >= 2 ? 2 : 1;
            for (int k = mark(closer).prev; k != opener;) { const int p = mark(k).prev; forget(k); k = p; }
            Inline e{.kind = c == '~' ? K::strike : c == '=' ? K::mark : use == 2 ? K::strong : K::emph};
            const auto a = mark(opener).at, z = mark(closer).at;
            e.kids.splice(e.kids.end(), out_, std::next(a), z);
            join(e.kids);
            if (fits(e)) out_.insert(z, std::move(e)); else out_.splice(z, e.kids);
            const auto spend = [&](int k) {
                Mark& m = mark(k);
                m.count -= use;
                m.at->text.resize(static_cast<std::size_t>(m.count));
                if (m.count == 0) { out_.erase(m.at); forget(k); return true; }
                return false;
            };
            (void)spend(opener);
            const int next = mark(closer).next;
            if (spend(closer)) closer = next;
        }
        while (last_ >= 0 && last_ != bottom) forget(last_);
    }

    /// Not in too many others already.
    [[nodiscard]] static bool fits(Inline& x) {
        for (const auto& k : x.kids) x.deep = std::max(x.deep, k.deep + 1);
        return x.deep < kDeepest;
    }
    /// Letters beside letters are one span.
    static void join(List& l) {
        for (auto it = l.begin(); it != l.end();) {
            if (it->kind != K::text) { ++it; continue; }
            if (it->text.empty()) { it = l.erase(it); continue; }
            const auto next = std::next(it);
            if (next != l.end() && next->kind == K::text) { it->text += next->text; l.erase(next); continue; }
            ++it;
        }
    }
    /// me@x.org in the words, a link as an address is.
    static void mails(List& l) {
        for (auto it = l.begin(); it != l.end(); ++it) {
            if (it->kind == K::link) continue;
            mails(it->kids);
            if (it->kind != K::text) continue;
            for (auto at = it->text.find('@'); at != std::string::npos; at = it->text.find('@', at + 1)) {
                const std::string& t = it->text;
                auto a = at, e = at + 1;
                const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
                while (a > 0 && (word(t[a - 1]) || std::string_view(".-_+").contains(t[a - 1]))) --a;
                while (e < t.size() && (word(t[e]) || std::string_view(".-_").contains(t[e]))) ++e;
                if (e < t.size() && t[e] == '@') continue;
                while (e > at && t[e - 1] == '.') --e;
                const std::string who = t.substr(a, e - a);
                if (a == at || !t.substr(at, e - at).contains('.') || who.back() == '-' || who.back() == '_' || !mail(who)) continue;
                const std::string after = t.substr(e);
                Inline link{.kind = K::link, .dest = "mailto:" + who};
                link.kids.push_back({.text = who});
                it->text.resize(a);
                const auto here = l.insert(std::next(it), std::move(link));
                if (it->text.empty()) l.erase(it);
                it = here;
                if (!after.empty()) { it = l.insert(std::next(here), {.text = after}); at = static_cast<std::size_t>(-1); if (it->text.find('@') == std::string::npos) break; }
                else break;
            }
        }
    }
};

} // namespace

std::list<Inline> inlines(std::string_view text, const Tree& t, const std::map<std::string, Node*>& notes, Options opts) {
    return Reader(text, t, notes, opts).read();
}

std::size_t definition(std::string_view s, std::string& name, Ref& ref) {
    std::size_t i = std::min(s.find_first_not_of(' '), s.size());
    std::string_view label_;
    if (i > 3 || !label(s, i, label_) || i >= s.size() || s[i] != ':' || label_.find_first_not_of(" \t\n") == std::string_view::npos) return 0;
    ++i;
    gap(s, i);
    if (!address(s, i, ref.dest)) return 0;
    const auto line_ends = [&](std::size_t k) {   // past the line's end when nothing else is on it, else 0
        while (k < s.size() && (s[k] == ' ' || s[k] == '\t')) ++k;
        return k >= s.size() ? s.size() : s[k] == '\n' ? k + 1 : 0;
    };
    const std::size_t bare = line_ends(i);
    std::size_t k = i;
    gap(s, k);
    std::size_t used = bare;
    if (k > i && title(s, k, ref.title)) {
        if (const auto e = line_ends(k)) used = e;
        else ref.title.clear();
    }
    if (used == 0) return 0;
    name = cm::normalize_label(label_);
    return used;
}

std::string plain(const std::list<Inline>& spans) {
    std::string out;
    for (const auto& s : spans) {
        if (s.kind == K::text || s.kind == K::code || s.kind == K::math) out += s.text;
        else if (s.kind == K::soft || s.kind == K::hard) out += ' ';
        else out += plain(s.kids);
    }
    return out;
}

std::string_view emoji(std::string_view name) {
    const auto it = std::ranges::lower_bound(kEmoji, name, {}, [](const auto& e) { return e.name; });
    return it != std::end(kEmoji) && it->name == name ? it->is : std::string_view();
}

} // namespace eemacs::core::markdown::tree
