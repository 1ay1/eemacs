// eemacs::office — reStructuredText as Markdown, with what Sphinx adds to it.

#include "kinds.hpp"
#include "markup.hpp"
#include "xml.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <optional>
#include <utility>

namespace eemacs::office {

namespace {

constexpr int kDeep = 40;
constexpr std::size_t kNear = 4000;   // how far away a sign's other end may be
constexpr std::size_t kSwapped = 1 << 20;   // letters put in for |this|: one may hold two of the next, and so on

[[nodiscard]] bool word_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }
[[nodiscard]] bool digit(char c) { return c >= '0' && c <= '9'; }
[[nodiscard]] bool gap(char c) { return c == ' ' || c == '\n'; }

/// The one sign a line is made of (a title's line, a table's edge is not one); 0 for another line.
[[nodiscard]] char ruled(std::string_view l) {
    if (l.empty() || !std::ispunct(static_cast<unsigned char>(l[0])) || l.find_first_not_of(l[0]) != l.npos) return 0;
    return l[0];
}
/// How names are compared: small letters, single spaces.
[[nodiscard]] std::string named(std::string_view s) {
    std::string out;
    for (const char c : lower(trimmed(s))) { if (c == '`' || c == '\\') continue; if (!gap(c)) out += c; else if (!out.empty() && out.back() != ' ') out += ' '; }
    return out;
}

struct Item { std::string label; std::size_t words = 0; long n = 0; char mark = 0; };   // label "": a bullet
[[nodiscard]] std::optional<Item> item(std::string_view l) {
    Item i;
    if (l.empty()) return std::nullopt;
    const auto after = [&](std::size_t at) { return at == l.size() || l[at] == ' '; };
    if (std::string_view("-*+").contains(l[0]) || l.starts_with("•") || l.starts_with("‣")) {
        const std::size_t n = static_cast<unsigned char>(l[0]) >= 0x80 ? 3 : 1;
        if (!after(n)) return std::nullopt;
        i.mark = l[0], i.words = l.find_first_not_of(' ', n);
    } else {
        std::size_t at = l[0] == '(' ? 1 : 0;
        const std::size_t from = at;
        while (at < l.size() && at - from < 9 && (std::isalnum(static_cast<unsigned char>(l[at])) || (l[at] == '#' && at == from))) ++at;
        const std::string_view n = l.substr(from, at - from);
        if (n.empty() || at >= l.size() || (l[at] != '.' && l[at] != ')') || (from == 1 && l[at] != ')') || !after(at + 1)) return std::nullopt;
        const bool number = std::ranges::all_of(n, digit), roman = n.find_first_not_of("ivxlcdm") == n.npos || n.find_first_not_of("IVXLCDM") == n.npos;
        if (!number && n != "#" && n.size() > 1 && !roman) return std::nullopt;
        if (at + 1 == l.size() && !number) return std::nullopt;
        i.mark = l[at], i.n = number ? std::atol(std::string(n).c_str()) : 0;
        i.label = number || n == "#" ? std::string(n) + "." : std::string(l.substr(0, at + 1));
        i.words = l.find_first_not_of(' ', at + 1);
    }
    if (i.words == l.npos) i.words = l.size();
    return i;
}
/// ":name: words" is where the words start, and the name.
struct Field { std::string name; std::size_t words = 0; };
[[nodiscard]] std::optional<Field> field(std::string_view l) {
    if (l.size() < 3 || l[0] != ':' || l[1] == ':' || l[1] == ' ' || l[1] == '`') return std::nullopt;
    for (std::size_t i = 1; i < l.size(); ++i) {
        if (l[i] == '\\') { ++i; continue; }
        if (l[i] == '`') return std::nullopt;
        if (l[i] == ':' && (i + 1 == l.size() || l[i + 1] == ' ')) return Field{std::string(l.substr(1, i - 1)), std::min(l.find_first_not_of(' ', i + 1), l.size())};
    }
    return std::nullopt;
}
/// "-o FILE, --out=FILE  what it does": where the last part starts, or the line's end; 0 for another line.
[[nodiscard]] std::size_t option(std::string_view l) {
    if (l.size() < 2 || (l[0] != '-' && l[0] != '/') || !(std::isalnum(static_cast<unsigned char>(l[1])) || (l[1] == '-' && l.size() > 2 && std::isalpha(static_cast<unsigned char>(l[2]))))) return 0;
    const auto two = l.find("  ");
    if (two == l.npos) return l.contains(' ') && !l.contains(", ") && std::ranges::count(l, ' ') > 1 ? 0 : l.size();
    return l.find_first_not_of(' ', two);
}
[[nodiscard]] bool simple_edge(std::string_view l) { return l.size() >= 3 && l.starts_with("==") && l.contains(' ') && l.find_first_not_of("= ") == l.npos; }
[[nodiscard]] bool grid_edge(std::string_view l) { return l.size() >= 3 && l.starts_with('+') && l.ends_with('+') && l.find_first_not_of("+-=") == l.npos; }
/// The byte column `column` characters into `l`: tables are drawn in characters.
[[nodiscard]] std::size_t byte_at(std::string_view l, std::size_t column) {
    std::size_t i = 0;
    for (; i < l.size() && column > 0; --column) for (++i; i < l.size() && (static_cast<unsigned char>(l[i]) & 0xC0) == 0x80;) ++i;
    return i;
}

struct Directive { std::string name, about; std::map<std::string, std::string> options; Lines in; };

struct Rst {
    std::map<std::string, std::string> places, swaps;   // names and where they go; |this| and what stands for it
    std::map<std::string, Directive>   drawn;           // |this| is a picture
    std::string                        order;           // of the titles' signs: the first is the top
    Lines                              nameless;        // `x`__
    std::size_t                        nameless_at = 0;
    bool                               titled = false;
    int                                depth = 0, numbered = 0;
    std::size_t                        swapped = 0;

    // ── Words ────────────────────────────────────────────────────────────

    [[nodiscard]] std::string words(std::string_view s, const Look& l = {}) { Words w; line(s, w, l); return w.take(); }
    [[nodiscard]] static std::string plain(std::string_view s) {
        std::string out;
        for (std::size_t i = 0; i < s.size(); ++i) { if (s[i] == '\\' && i + 1 < s.size()) { if (!gap(s[++i])) out += s[i]; } else out += s[i] == '\n' ? ' ' : s[i]; }
        return out;
    }
    [[nodiscard]] std::string goal(std::string_view name) const {
        std::string n = named(name);
        for (int i = 0; i < 5; ++i) {
            const auto it = places.find(n);
            if (it == places.end()) return {};
            if (!it->second.ends_with('_') || it->second.contains(':')) return it->second;
            n = named(std::string_view(it->second).substr(0, it->second.size() - 1));   // another name for it
        }
        return {};
    }
    /// "words <where>" is both.
    [[nodiscard]] static std::pair<std::string, std::string> both(std::string_view in) {
        const auto open = in.rfind('<');
        if (open == in.npos || !in.ends_with('>')) return {std::string(in), {}};
        std::string where;
        for (const char c : in.substr(open + 1, in.size() - open - 2)) if (!gap(c)) where += c;
        return {trimmed(in.substr(0, open)), where};
    }
    void picture(const Directive& d, Words& w, const Look& l) {
        const auto of = [&](const char* k) { const auto it = d.options.find(k); return it == d.options.end() ? std::string() : it->second; };
        const auto px = [&](const char* k) { const std::string v = of(k); return v.ends_with('%') || v.ends_with("em") ? 0 : std::atof(v.c_str()); };
        std::string to = of("target");
        if (to.ends_with('_')) to = goal(to.substr(0, to.size() - 1));
        w.raw(picture_tag(trimmed(d.about), of("alt"), px("width"), px("height")), to.empty() ? l.link : to);
    }
    void role(const std::string& name, std::string_view in, Words& w, Look l) {
        std::string r = name.substr(name.rfind(':') == name.npos ? 0 : name.rfind(':') + 1);
        if (r == "pep-reference" || r == "rfc-reference") r.resize(3);
        if (r == "math") return w.raw(math(in, false));
        if (r == "raw" || r == "raw-html") return;
        const auto [said, where] = both(in);
        if (r == "sub" || r == "subscript" || r == "sup" || r == "superscript") l.lift = r.starts_with("sub") ? -1 : 1;
        else if (r == "strong") l.bold = true;
        else if (r == "emphasis" || r == "title-reference" || r == "title" || r == "t" || r == "dfn" || r == "term" || r == "abbr" || r == "del" || r == "guilabel" || r == "menuselection") {
            l.italic = r != "del" && r != "abbr" && r != "guilabel" && r != "menuselection", l.strike = r == "del", l.bold = r == "guilabel" || r == "menuselection";
            std::string t = plain(where.empty() || r != "term" ? in : said);
            for (std::size_t at; (at = t.find("-->")) != t.npos;) t.replace(at, 3, "→");
            return w.add(t, l);
        } else if (r == "ref" || r == "numref" || r == "any") {
            const std::string label = where.empty() ? std::string(in) : where;
            l.link = goal(label);
            const auto t = titles.find(named(label));
            return w.add(!where.empty() ? said : t != titles.end() ? t->second : plain(in), l);
        } else if (r == "doc") return w.add(said, l);
        else if (r == "pep" || r == "rfc") {
            const std::string n = where.empty() ? said : where;
            l.link = r == "pep" ? "https://peps.python.org/pep-" + std::string(n.size() < 4 ? 4 - n.size() : 0, '0') + n + "/" : "https://www.rfc-editor.org/rfc/rfc" + n;
            return w.add(where.empty() ? (r == "pep" ? "PEP " : "RFC ") + said : said, l);
        } else if (r == "samp") l.code = true;
        else {   // :func:`~os.path.join` and all the others name things
            std::string t = plain(said);
            if (t.starts_with('!')) t.erase(0, 1);
            if (t.starts_with('~')) t = t.substr(t.rfind('.') == t.npos ? 1 : t.rfind('.') + 1);
            if ((r == "func" || r == "meth" || r == "c:func") && where.empty() && !t.ends_with(')')) t += "()";
            l.code = where.empty();
            return w.add(t, l);
        }
        w.add(plain(in), l);
    }
    void line(std::string_view s, Words& w, const Look& l) {
        if (depth > kDeep) { w.add(s, l); return; }
        ++depth;
        std::string text;
        const auto flush = [&] { w.add(text, l); text.clear(); };
        const auto opens = [&](std::size_t i) {
            if (i > 0 && i + 1 < s.size() && (s[i - 1] == '"' || s[i - 1] == '\'') && s[i + 1] == s[i - 1]) return false;   // "*" is about the sign
            return i == 0 || gap(s[i - 1]) || std::string_view("-:/'\"<([{").contains(s[i - 1]) || static_cast<unsigned char>(s[i - 1]) >= 0x80;
        };
        // where `end` closes what started before `from`: right after a word, and before no word
        const auto until = [&](std::size_t from, std::string_view end) {
            const std::string_view in = s.substr(0, std::min(s.size(), from + kNear));
            for (std::size_t e = from; (e = in.find(end, e)) != s.npos; ++e) {
                if (end == "*" && in.substr(e).starts_with("**")) { ++e; continue; }   // bold in what leans
                while (end == "**" && in.substr(e).starts_with("***")) ++e;
                const std::size_t a = e + end.size();
                if (e > from && !gap(s[e - 1]) && (end == "``" || s[e - 1] != '\\') && (a >= s.size() || !word_char(s[a]) || static_cast<unsigned char>(s[a]) >= 0x80)) return e;
            }
            return s.npos;
        };
        for (std::size_t i = 0; i < s.size();) {
            const std::string_view rest = s.substr(i);
            const char c = s[i], next = i + 1 < s.size() ? s[i + 1] : ' ';
            if (c == '\n') { text += ' ', ++i; continue; }
            if (c == '\\') { if (i + 1 < s.size() && !gap(next)) text += next; i += 2; continue; }
            if (opens(i) && !gap(next)) {
                if (rest.starts_with("``")) if (const auto e = until(i + 2, "``"); e != s.npos) { flush(); Look to = l; to.code = true; w.add(s.substr(i + 2, e - i - 2), to); i = e + 2; continue; }
                if (rest.starts_with("**")) { if (const auto e = until(i + 2, "**"); e != s.npos) { flush(); Look to = l; to.bold = true; line(s.substr(i + 2, e - i - 2), w, to); i = e + 2; continue; } }
                else if (c == '*') if (const auto e = until(i + 1, "*"); e != s.npos) { flush(); Look to = l; to.italic = true; line(s.substr(i + 1, e - i - 1), w, to); i = e + 1; continue; }
                if (c == '|') if (const auto e = until(i + 1, "|"); e != s.npos) {
                    const std::string name = named(s.substr(i + 1, e - i - 1));
                    const std::string_view after = s.substr(e + 1);
                    const std::size_t under = after.starts_with("__") ? 2 : after.starts_with('_') ? 1 : 0;
                    Look to = l;
                    if (under == 1) to.link = goal(name);
                    if (const auto d = drawn.find(name); d != drawn.end()) { flush(), picture(d->second, w, to), i = e + 1 + under; continue; }
                    if (const auto it = swaps.find(name); it != swaps.end() && swapped < kSwapped) { flush(); swapped += it->second.size() + 1; line(it->second, w, to); i = e + 1 + under; continue; }
                }
                if (c == '[') if (const auto e = rest.substr(0, 80).find("]_"); e != rest.npos && e > 1 && !rest.substr(0, e).contains(' ')) {
                    std::string_view n = rest.substr(1, e - 1);
                    flush();
                    w.raw("[^" + note(n, true) + "]");
                    i += e + 2;
                    continue;
                }
                if (c == '_' && next == '`') if (const auto e = until(i + 2, "`"); e != s.npos) { flush(); const auto name = s.substr(i + 2, e - i - 2); w.raw(anchor("at-" + slug(name))); w.add(name, l); i = e + 1; continue; }
                std::string of;
                std::size_t tick = i;
                if (c == ':') { std::size_t n = 1; while (n < rest.size() && n < 60 && (std::isalnum(static_cast<unsigned char>(rest[n])) || std::string_view("-_+.:").contains(rest[n]))) ++n; if (n > 2 && n < rest.size() && rest[n] == '`' && rest[n - 1] == ':') of = rest.substr(1, n - 2), tick = i + n; }
                if (s[tick] == '`' && !s.substr(tick).starts_with("``")) if (const auto e = until(tick + 1, "`"); e != s.npos) {
                    const std::string in(s.substr(tick + 1, e - tick - 1));
                    const std::string_view after = s.substr(e + 1);
                    flush();
                    i = e + 1;
                    if (of.empty() && after.starts_with('_')) {
                        const auto [said, where] = both(in);
                        Look to = l;
                        i += after.starts_with("__") ? 2 : 1;
                        to.link = !where.empty() ? where.ends_with('_') ? goal(where.substr(0, where.size() - 1)) : where : after.starts_with("__") ? next_nameless() : goal(in);
                        w.add(plain(said), to);
                    } else if (of.empty() && after.starts_with(':')) {
                        const auto n = after.find(':', 1);
                        if (n != after.npos && n > 1 && !after.substr(0, n).contains(' ')) of = after.substr(1, n - 1), i += n + 1;
                        role(of.empty() ? "title" : of, in, w, l);
                    } else if (of.empty()) { Look to = l; to.italic = true; w.add(plain(in), to); }
                    else role(of, in, w, l);
                    continue;
                }
                if (const auto n = web_address(rest); n > 0 && l.link.empty()) { flush(); Look to = l; to.link = rest.substr(0, n); w.add(to.link, to); i += n; continue; }
                if (word_char(c)) {   // name_
                    std::size_t n = 1;
                    while (n < rest.size() && (word_char(rest[n]) || (std::string_view("-_.+:").contains(rest[n]) && n + 1 < rest.size() && word_char(rest[n + 1])))) ++n;
                    if (n < rest.size() && rest[n] == '_' && (n + 1 == rest.size() || !word_char(rest[n + 1]))) {
                        const std::string name(rest.substr(0, n));
                        const bool two = rest.substr(n).starts_with("__");
                        if (const std::string to = two ? next_nameless() : goal(name); !to.empty()) { flush(); Look at = l; at.link = to; w.add(name, at); i += n + (two ? 2 : 1); continue; }
                    }
                    text += rest.substr(0, n), i += n;
                    continue;
                }
            }
            text += c, ++i;
        }
        flush();
        --depth;
    }
    [[nodiscard]] std::string next_nameless() {
        if (nameless_at >= nameless.size()) return {};
        const std::string& to = nameless[nameless_at++];
        return to.ends_with('_') && !to.contains(':') ? goal(to.substr(0, to.size() - 1)) : to;
    }
    /// A note's name: "#" and "*" are counted, where it is meant and where it is.
    [[nodiscard]] std::string note(std::string_view n, bool meant) {
        if (n == "#" || n == "*") return "auto" + std::string(n == "#" ? "" : "s") + std::to_string(++counted[{n[0], meant}]);
        std::string out;
        for (const char c : n) if (word_char(c) || c == '-' || c == '_' || c == '.') out += c;
        return out.empty() ? "note" : out;
    }
    std::map<std::pair<char, bool>, int> counted;
    std::map<std::string, std::string>   titles;   // of the place a label stands before

    // ── Blocks ───────────────────────────────────────────────────────────

    [[nodiscard]] std::string apart(const Lines& in, bool cell = false) {
        Page p(cell);
        if (depth <= kDeep) { ++depth; blocks(in, p, false); --depth; }
        return p.take();
    }
    /// Where the lines after `i` that are set in more than `than` end.
    [[nodiscard]] static std::size_t inner(const Lines& in, std::size_t i, std::size_t than = 0) {
        std::size_t e = i;
        for (; i < in.size(); ++i) { if (blank(in[i])) continue; if (indent(in[i]) <= than) break; e = i + 1; }
        return e;
    }
    /// The words after a mark and the lines under them.
    [[nodiscard]] static Lines held(const Lines& in, std::size_t i, std::size_t e, std::size_t words) {
        Lines rest = moved(in, i + 1, e);
        const std::string first(std::string_view(in[i]).substr(std::min(words, in[i].size())));
        if (i + 1 < e && blank(in[i + 1])) rest.insert(rest.begin(), "");
        if (!first.empty()) rest.insert(rest.begin(), first);
        return rest;
    }
    [[nodiscard]] static Directive directive(const Lines& in, std::size_t i, std::size_t e, std::size_t name, std::size_t colons) {
        Directive d;
        d.name = lower(std::string_view(in[i]).substr(name, colons - name));
        d.about = trimmed(std::string_view(in[i]).substr(colons + 2));
        const Lines rest = moved(in, i + 1, e);
        const bool apart = i + 1 < e && blank(in[i + 1]);
        std::size_t at = 0;
        if (!apart) for (; at < rest.size() && !blank(rest[at]) && !field(rest[at]); ++at) d.about += "\n" + rest[at];
        std::string last;
        if (!apart) for (; at < rest.size() && !blank(rest[at]); ++at) {
            if (const auto f = field(rest[at])) d.options[last = lower(f->name)] = rest[at].substr(f->words);
            else if (!last.empty()) d.options[last] += "\n" + trimmed(rest[at]);
        }
        d.in = moved(rest, at, rest.size());
        return d;
    }
    void listed(const Directive& d, Page& page) {   // list-table: a list of lists
        Rows rows;
        for (std::size_t i = 0; i < d.in.size();) {
            const auto row = item(d.in[i]);
            if (!row) { ++i; continue; }
            const std::size_t e = inner(d.in, i + 1);
            Lines cells = held(d.in, i, e, row->words);
            rows.emplace_back();
            for (std::size_t c = 0; c < cells.size();) {
                const auto cell = item(cells[c]);
                if (!cell) { ++c; continue; }
                const std::size_t ce = inner(cells, c + 1);
                rows.back().push_back(apart(held(cells, c, ce, cell->words), true));
                c = ce;
            }
            i = e;
        }
        page.table(std::move(rows));
    }
    void valued(const Directive& d, Page& page) {   // csv-table
        Rows rows;
        const auto read = [&](std::string_view s) {
            std::vector<std::string> row;
            for (std::size_t i = 0; i <= s.size();) {
                std::string c;
                while (i < s.size() && s[i] == ' ') ++i;
                if (i < s.size() && s[i] == '"') { for (++i; i < s.size(); ++i) { if (s[i] == '"') { if (i + 1 < s.size() && s[i + 1] == '"') ++i; else { ++i; break; } } c += s[i]; } i = std::min(s.find(',', i), s.size()); }
                else { const auto e = std::min(s.find(',', i), s.size()); c = s.substr(i, e - i), i = e; }
                row.push_back(words(trimmed(c)));
                ++i;
            }
            rows.push_back(std::move(row));
        };
        if (const auto h = d.options.find("header"); h != d.options.end()) read(h->second);
        std::string one;
        for (const auto& l : d.in) { one += (one.empty() ? "" : "\n") + l; if (std::ranges::count(one, '"') % 2 == 0) { if (!blank(one)) read(one); one.clear(); } }
        page.table(std::move(rows));
    }
    void shown(const Directive& d, Page& page) {
        const auto of = [&](const char* k) { const auto it = d.options.find(k); return it == d.options.end() ? std::string() : it->second; };
        const auto is = [&](std::initializer_list<std::string_view> all) { return std::ranges::find(all, d.name) != all.end(); };
        const auto title = [&] { if (!d.about.empty()) page.paragraph(words(d.about, Look{.italic = true})); };
        const auto with_about = [&] { Lines all = lines(d.about); if (!all.empty() && !d.in.empty()) all.push_back(""); all.insert(all.end(), d.in.begin(), d.in.end()); return apart(all); };
        if (const std::string name = of("name"); !name.empty()) page.block(anchor("at-" + slug(name)));
        if (is({"code", "code-block", "sourcecode", "highlight-code", "prompt", "parsed-literal", "testcode", "testoutput", "doctest", "productionlist", "graphviz", "digraph", "literalinclude", "ipython", "plot"})) {
            if (!of("caption").empty()) page.paragraph(words(of("caption"), Look{.italic = true}));
            if (d.name == "literalinclude") return page.paragraph("*Shows the file* `" + trimmed(d.about) + "`");
            const std::string lang = is({"code", "code-block", "sourcecode"}) ? language(d.about) : is({"testcode", "doctest", "ipython"}) ? "python" : "";
            if (!d.in.empty()) page.code(joined(d.in), lang == "none" || lang == "text" ? "" : lang);
        } else if (is({"image", "figure"})) {
            Words w;
            picture(d, w, {});
            page.block("<p>" + w.take() + "</p>");
            if (d.name == "figure" && !d.in.empty()) page.block(apart(d.in));
        } else if (d.name == "math") page.block(math(d.about + (d.about.empty() ? "" : "\n") + joined(d.in), true));
        else if (is({"note", "tip", "hint", "important", "warning", "danger", "error", "caution", "attention", "seealso", "admonition", "todo", "versionadded", "versionchanged", "deprecated", "versionremoved"})) {
            const bool named = d.name == "admonition", version = d.name.starts_with("version") || d.name == "deprecated";
            if (version) {
                const auto e = std::min(d.about.find_first_of(" \n"), d.about.size());
                const std::string v = d.about.substr(0, e), said = trimmed(std::string_view(d.about).substr(e));
                page.paragraph("*" + std::string(d.name == "versionadded" ? "New in " : d.name == "versionchanged" ? "Changed in " : d.name == "deprecated" ? "Deprecated since " : "Removed in ") + escaped(v) + (said.empty() && d.in.empty() ? "" : ":") + "* " + words(said));
                if (!d.in.empty()) page.block(set_in(apart(d.in)));
                return;
            }
            const std::string kind = is({"note", "seealso", "admonition", "todo"}) ? "note" : is({"tip", "hint"}) ? "tip" : is({"important", "attention"}) ? "important" : is({"warning"}) ? "warning" : "caution";
            std::string md = named ? "**" + escaped(d.about) + "**\n\n" + apart(d.in) : with_about();
            if (d.name == "seealso") md = "**See also**\n\n" + md;
            page.block(boxed(kind, md));
        } else if (is({"topic", "sidebar"})) page.block(under("**" + escaped(d.about) + "**\n\n" + apart(d.in), "> "));
        else if (is({"epigraph", "highlights", "pull-quote"})) page.block(under(with_about(), "> "));
        else if (d.name == "rubric") page.paragraph("**" + words(d.about) + "**");
        else if (d.name == "centered") page.paragraph("**" + words(d.about) + "**", 'c');
        else if (d.name == "table") { title(); page.block(apart(d.in)); }
        else if (d.name == "list-table") { title(); listed(d, page); }
        else if (d.name == "csv-table") { title(); if (d.options.contains("file")) page.paragraph("*Shows the file* `" + of("file") + "`"); valued(d, page); }
        else if (is({"contents", "raw", "meta", "index", "highlight", "default-role", "role", "class", "sectnum", "currentmodule", "module", "py:module", "py:currentmodule", "tabularcolumns", "header", "footer", "title", "testsetup", "testcleanup", "program", "target-notes", "restructuredtext-test-directive", "date", "unicode", "include", "only", "ifconfig"})) {
            if (d.name == "include") page.paragraph("*Goes on with the file* `" + trimmed(d.about) + "`");
            if (d.name == "only" || d.name == "ifconfig" || (d.name == "class" && !d.in.empty())) page.block(apart(d.in));
        } else if (d.name == "toctree") {
            if (!d.options.contains("hidden")) for (const auto& l : d.in) if (!blank(l) && !l.starts_with(':')) page.item(0, "", escaped(both(l).first));
        } else if (is({"line-block", "container", "compound", "rst-class", "tab", "tabs", "group-tab", "tab-set", "tab-item", "grid", "grid-item", "grid-item-card", "card", "dropdown", "details", "collapse", "hlist", "glossary"})) {
            if (is({"tab", "group-tab", "tab-item", "grid-item-card", "card", "dropdown", "details", "collapse"}) && !d.about.empty()) page.paragraph("**" + words(d.about) + "**");
            page.block(apart(d.in));
        } else {   // py:function and its like: what it is about, and under it what is said
            for (const auto& l : lines(d.about)) if (!blank(l)) page.block("`" + language_free(l) + "`");
            if (!d.in.empty()) page.block(d.about.empty() ? apart(d.in) : set_in(apart(d.in)));
        }
    }
    [[nodiscard]] static std::string language_free(std::string s) { std::ranges::replace(s, '`', '\''); return trimmed(s); }

    void grid(const Lines& in, Page& page) {
        // each cell from its upper left corner: right along its edge, and down to a line that closes it
        Lines t = in;
        std::size_t wide = 0;
        std::vector<std::vector<std::size_t>> at;   // the bytes the characters start at
        for (auto& l : t) { std::vector<std::size_t> a; for (std::size_t i = 0; i < l.size(); ++i) if ((static_cast<unsigned char>(l[i]) & 0xC0) != 0x80) a.push_back(i); wide = std::max(wide, a.size()); a.push_back(l.size()); at.push_back(std::move(a)); }
        const auto sign = [&](std::size_t r, std::size_t c) { return r < t.size() && c + 1 < at[r].size() ? t[r][at[r][c]] : ' '; };
        std::vector<std::size_t> columns, edges;
        for (std::size_t c = 0; c < wide; ++c) for (std::size_t r = 0; r < t.size(); ++r) if (sign(r, c) == '+') { columns.push_back(c); break; }
        for (std::size_t r = 0; r < t.size(); ++r) if (sign(r, 0) == '+') edges.push_back(r);
        if (t.size() * wide > 4'000'000 || columns.size() > 300) return page.code(joined(in));
        std::map<std::size_t, std::size_t> row, column;
        for (const auto r : edges) row.emplace(r, row.size());
        for (const auto c : columns) column.emplace(c, column.size());
        Rows rows(edges.size() > 1 ? edges.size() - 1 : 0, std::vector<std::string>(columns.size() > 1 ? columns.size() - 1 : 0));
        std::size_t work = 0;
        for (std::size_t r = 0; r + 1 < t.size(); ++r) for (const auto c : columns) {
            if (sign(r, c) != '+' || sign(r + 1, c) != '|' || (sign(r, c + 1) != '-' && sign(r, c + 1) != '=')) continue;
            std::size_t right = c + 1, down = r + 1;
            for (; right < wide && sign(r, right) != ' ' ; ++right) if (sign(r, right) == '+' && (sign(r + 1, right) == '|' || sign(r + 1, right) == '+')) break;
            const auto closes = [&](std::size_t d) { for (std::size_t x = c; x <= right; ++x) { if (++work > 20'000'000) return true; const char s = sign(d, x); if (s != '-' && s != '=' && s != '+') return false; } return true; };
            while (down < t.size() && !closes(down)) ++down;
            if (down >= t.size() || !row.contains(r) || !column.contains(c)) continue;
            Lines cell;
            for (std::size_t y = r + 1; y < down; ++y) { const auto n = at[y].size() - 1, a = std::min(c + 1, n), b = std::min(right, n); std::string l = t[y].substr(at[y][a], at[y][b] - at[y][a]); l.erase(l.find_last_not_of(' ') + 1); cell.push_back(std::move(l)); }
            if (row[r] < rows.size() && column[c] < rows[row[r]].size()) rows[row[r]][column[c]] = apart(moved(cell, 0, cell.size()), true);
        }
        page.table(std::move(rows));
    }
    void simple(const Lines& in, std::size_t& i, Page& page) {
        std::vector<std::size_t> from;
        for (std::size_t c = 0; c < in[i].size(); ++c) if (in[i][c] == '=' && (c == 0 || in[i][c - 1] == ' ')) from.push_back(c);
        std::size_t e = i + 1, edges = 1;
        for (; e < in.size(); ++e) if (simple_edge(in[e])) { ++edges; if (edges == 3 || e + 1 >= in.size() || blank(in[e + 1])) break; }
        if (e >= in.size()) { page.code(joined(moved(in, i, in.size()))); i = in.size(); return; }
        Rows rows;
        std::vector<Lines> cells;
        const auto end = [&] { if (cells.empty()) return; rows.emplace_back(); for (const auto& c : cells) rows.back().push_back(apart(moved(c, 0, c.size()), true)); cells.clear(); };
        for (++i; i < e; ++i) {
            const std::string& l = in[i];
            if (simple_edge(l) || (l.starts_with("--") && l.find_first_not_of("- ") == l.npos)) { end(); continue; }
            if (blank(l)) { for (auto& c : cells) c.emplace_back(); continue; }
            const auto part = [&](std::size_t c) { const auto a = byte_at(l, from[c]), b = c + 1 < from.size() ? byte_at(l, from[c + 1]) : l.size(); std::string s = l.substr(a, b - a); s.erase(s.find_last_not_of(' ') + 1); return s; };
            if (cells.empty() || !blank(part(0))) { end(); cells.resize(from.size()); }
            for (std::size_t c = 0; c < from.size(); ++c) {
                // words that go on over the gap between two columns are of the first
                const auto at = byte_at(l, from[c]);
                std::size_t into = c;
                while (into > 0 && at < l.size() && l[byte_at(l, from[into] - 1)] != ' ' && l[byte_at(l, from[into])] != ' ') --into;
                if (into != c && !cells[into].empty()) cells[into].back() += part(c), cells[c].emplace_back();
                else cells[c].push_back(part(c));
            }
        }
        end();
        i = e + 1;
        page.table(std::move(rows));
    }
    /// ".. " and what it is; `i` goes behind it.
    void dots(const Lines& in, std::size_t& i, Page& page) {
        const std::size_t e = inner(in, i + 1);
        const std::string& l = in[i];
        const std::string_view t = std::string_view(l).substr(std::min(l.find_first_not_of(' ', 2), l.size()));
        const std::size_t name = l.size() - t.size(), was = i;
        i = std::max(e, i + 1);
        if (t.starts_with('_')) { if (t != "__:" && !t.starts_with("__")) if (const auto to = target(in, was)) if (to->second.empty()) page.block(anchor("at-" + slug(to->first))); return; }
        if (t.starts_with('|')) return;
        if (t.starts_with('[')) if (const auto to = t.find(']'); to != t.npos && to > 1) {
            const std::string md = apart(held(in, was, e, name + to + 2));
            page.block("[^" + note(t.substr(1, to - 1), false) + "]: " + (md.empty() ? md : hung("    ", md).substr(4)));
            return;
        }
        if (const auto c = l.find("::", name); c != l.npos && !std::string_view(l).substr(name, c - name).contains(' ') && c > name) shown(directive(in, was, e, name, c), page);
    }
    /// ".. _name: where": the name and where, "" for this place.
    [[nodiscard]] static std::optional<std::pair<std::string, std::string>> target(const Lines& in, std::size_t i) {
        const std::string& l = in[i];
        const auto at = l.find('_');
        if (at == l.npos || !l.starts_with(".. ") ) return std::nullopt;
        const bool ticks = l.compare(at, 2, "_`") == 0;
        std::size_t c = ticks ? l.find("`:", at) : at;
        if (ticks) { if (c == l.npos) return std::nullopt; ++c; }
        else while ((c = l.find(':', c)) != l.npos && (l[c - 1] == '\\' || (c + 1 < l.size() && l[c + 1] != ' '))) ++c;
        if (c == l.npos) return std::nullopt;
        std::string where = trimmed(std::string_view(l).substr(c + 1));
        for (std::size_t e = i + 1; e < in.size() && !blank(in[e]) && indent(in[e]) > 0; ++e) where += trimmed(in[e]);
        std::string name = named(std::string_view(l).substr(at + 1, c - at - 1));
        return std::pair{std::move(name), plain(where)};
    }
    /// A title at `i`: its words' line, its sign (an overline's in small), and the lines it takes.
    struct Title { std::size_t words = 0, takes = 0; std::string sign; };
    [[nodiscard]] static std::optional<Title> title(const Lines& in, std::size_t i) {
        const char r = ruled(in[i]);
        if (r && i + 2 < in.size() && in[i].size() >= 2 && ruled(in[i + 2]) == r && !blank(in[i + 1]) && in[i + 2].size() >= 2 && (in[i].size() >= 4 || in[i].size() >= trimmed(in[i + 1]).size())) return Title{i + 1, 3, {r, 'o'}};
        if (blank(in[i]) || i + 1 >= in.size() || in[i][0] == ' ' || (r && in[i].size() > 3)) return std::nullopt;
        const char u = ruled(in[i + 1]);
        if (!u || (in[i + 1].size() < 4 && in[i + 1].size() < in[i].size()) || in[i + 1].starts_with("::") || (u == '.' && in[i + 1].size() < 3)) return std::nullopt;
        return Title{i, 2, {u, 'u'}};
    }
    [[nodiscard]] int level(const std::string& sign) {
        std::size_t at = 0;
        for (; at < order.size(); at += 2) if (order.compare(at, 2, sign) == 0) break;
        if (at == order.size()) order += sign;
        return static_cast<int>(std::min<std::size_t>(at / 2 + 1, 6));
    }
    void blocks(const Lines& in, Page& page, bool top) {
        for (std::size_t i = 0; i < in.size();) {
            const std::string& l = in[i];
            if (blank(l)) { ++i; continue; }
            if (indent(l) > 0) {   // set in: a quote
                std::size_t e = inner(in, i);
                page.block(under(apart(moved(in, i, e)), "> "));
                i = std::max(e, i + 1);
                continue;
            }
            if (l == ".." || l.starts_with(".. ")) { dots(in, i, page); continue; }
            if (l.starts_with("__ ")) { ++i; continue; }
            if (top) if (const auto t = title(in, i)) {
                const std::string said = trimmed(in[t->words]);
                const int n = level(t->sign);
                page.heading(n, anchor("to-" + slug(said)) + words(said));
                i += t->takes;
                if (!titled) {   // what is said about the file itself comes right after its title
                    titled = true;
                    std::size_t f = i;
                    while (f < in.size() && blank(in[f])) ++f;
                    if (f < in.size() && field(in[f]) && n == 1) fields(in, i = f, page);
                }
                continue;
            }
            if (ruled(l) && l.size() >= 4 && (i + 1 >= in.size() || blank(in[i + 1]))) { page.block("---"); ++i; continue; }
            if (l == "::") { ++i; literal(in, i, page); continue; }
            if (grid_edge(l)) { std::size_t e = i; while (e < in.size() && (in[e].starts_with('+') || in[e].starts_with('|'))) ++e; grid(Lines(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(e)), page); i = e; continue; }
            if (simple_edge(l)) { simple(in, i, page); continue; }
            if (l == "|" || l.starts_with("| ")) {
                Words w;
                for (bool first = true; i < in.size() && (in[i] == "|" || in[i].starts_with("| ") || (indent(in[i]) > 0 && !blank(in[i]))); ++i, first = false) {
                    if (in[i][0] == ' ') { w.add(" "); line(trimmed(in[i]), w, {}); continue; }
                    const std::string_view s = std::string_view(in[i]).substr(std::min<std::size_t>(2, in[i].size()));
                    if (!first) w.add("\n");
                    for (std::size_t n = indent(s); n > 1; n -= 2) w.raw("\u2003");
                    line(s.substr(indent(s)), w, {});
                }
                page.paragraph(w.take());
                continue;
            }
            if (l.starts_with(">>> ")) { Lines said; for (; i < in.size() && !blank(in[i]); ++i) said.push_back(in[i]); page.code(joined(said), "python"); continue; }
            if (const auto it = item(l); it && !(it->label.size() > 0 && i + 1 < in.size() && !blank(in[i + 1]) && indent(in[i + 1]) == 0 && !item(in[i + 1]))) { list(in, i, page); continue; }
            if (field(l)) { fields(in, i, page); continue; }
            if (const auto o = option(l); o > 0 && (o < l.size() || (i + 1 < in.size() && indent(in[i + 1]) > 0))) {
                Rows rows{{"", ""}};
                while (i < in.size()) {
                    if (blank(in[i])) { std::size_t n = i; while (n < in.size() && blank(in[n])) ++n; if (n >= in.size() || option(in[n]) == 0) break; i = n; }
                    const auto at = option(in[i]);
                    if (at == 0) break;
                    const std::size_t e = std::max(inner(in, i + 1), i + 1);
                    Words w;
                    w.add(trimmed(std::string_view(in[i]).substr(0, at)), Look{.code = true});
                    rows.push_back({w.take(), apart(held(in, i, e, at), true)});
                    i = e;
                }
                page.table(std::move(rows));
                continue;
            }
            if (i + 1 < in.size() && !blank(in[i + 1]) && indent(in[i + 1]) > 0) {   // a word and what it means
                if (l.ends_with("::")) { page.paragraph(words(l.substr(0, l.size() - 1))); ++i; literal(in, i, page); continue; }
                const std::size_t e = inner(in, i + 1);
                std::string term;
                for (std::size_t a = 0; a <= l.size();) { const auto b = std::min(l.find(" : ", a), l.size()); term += a == 0 ? words(l.substr(0, b), Look{.bold = !l.starts_with('`')}) : " <sub>" + words(l.substr(a, b - a)) + "</sub>"; a = b + (b < l.size() ? 3 : 1); }
                page.paragraph(term);
                page.block(set_in(apart(moved(in, i + 1, e))));
                i = e;
                continue;
            }
            std::string all;
            bool block = false;
            for (; i < in.size() && !blank(in[i]); ++i) {
                if (!all.empty() && indent(in[i]) > 0 && all.ends_with("::")) break;
                all += (all.empty() ? "" : "\n") + in[i];
            }
            if (all.ends_with("::")) block = true, all.resize(all.size() - (all.ends_with(" ::") ? 3 : 1));
            page.paragraph(words(all));
            if (block) literal(in, i, page);
        }
    }
    void literal(const Lines& in, std::size_t& i, Page& page) {
        std::size_t e = inner(in, i);
        if (e == i) { while (e < in.size() && blank(in[e])) ++e; const char q = e < in.size() ? in[e][0] : ' '; if (!std::ispunct(static_cast<unsigned char>(q))) return; const std::size_t from = e; while (e < in.size() && in[e].starts_with(q)) ++e; i = from; }
        page.code(joined(moved(in, i, e)));
        i = e;
    }
    void fields(const Lines& in, std::size_t& i, Page& page) {
        Rows rows{{"", ""}};
        while (i < in.size()) {
            if (blank(in[i])) { std::size_t n = i; while (n < in.size() && blank(in[n])) ++n; if (n >= in.size() || !field(in[n])) break; i = n; }
            const auto f = field(in[i]);
            if (!f) break;
            const std::size_t e = std::max(inner(in, i + 1), i + 1);
            rows.push_back({"**" + escaped(plain(f->name)) + "**", apart(held(in, i, e, f->words), true)});
            i = e;
        }
        page.table(std::move(rows));
    }
    void list(const Lines& in, std::size_t& i, Page& page) {
        const auto first = item(in[i]);
        std::string out;
        long count = first->n > 0 ? first->n - 1 : 0;
        const bool strange = !first->label.empty() && first->n == 0 && first->label != "#.";   // a. b. ii)
        while (i < in.size()) {
            const auto it = item(in[i]);
            if (!it || it->mark != first->mark || it->label.empty() != first->label.empty() || (strange && it->n > 0) || (!strange && !it->label.empty() && it->n == 0 && it->label != "#.")) break;
            const std::size_t e = std::max(inner(in, i + 1), i + 1);
            std::string md = apart(held(in, i, e, it->words));
            if (strange) page.block(set_in(escaped(it->label) + "\u2002" + md));
            else out += hung(it->label.empty() ? page.cell() ? "• " : "- " : std::to_string(++count) + ". ", md);
            i = e;
            std::size_t n = i;
            while (n < in.size() && blank(in[n])) ++n;
            if (n >= in.size() || !item(in[n])) break;
            i = n;
        }
        page.block(out);
    }

    // ── The file ─────────────────────────────────────────────────────────

    void look(const Lines& in) {
        std::vector<std::string> waiting;   // labels: they are of what comes next
        for (std::size_t i = 0; i < in.size(); ++i) {
            const std::string& l = in[i];
            for (std::size_t at = 0; (at = l.find("_`", at)) != l.npos;) { const auto e = l.find('`', at + 2); if (e == l.npos) break; const std::string name = l.substr(at + 2, e - at - 2); if (!l.starts_with("..") && (at == 0 || !word_char(l[at - 1]))) places.try_emplace(named(name), "#at-" + slug(name)); at = e + 1; }
            if (blank(l)) continue;
            if (l.starts_with("__ ")) { nameless.push_back(trimmed(l.substr(3))); continue; }
            if (l.starts_with(".. __:")) { nameless.push_back(trimmed(l.substr(6))); continue; }
            if (l.starts_with(".. __ ")) { nameless.push_back(trimmed(l.substr(6))); continue; }
            if (l.starts_with(".. _")) { if (const auto t = target(in, i)) { places.insert_or_assign(t->first, t->second.empty() ? "#at-" + slug(t->first) : t->second); if (t->second.empty()) waiting.push_back(t->first); } continue; }
            if (l.starts_with(".. |")) {
                const auto e = l.find("| ", 4), c = e == l.npos ? e : l.find("::", e);
                if (c == l.npos) continue;
                Directive d = directive(in, i, std::max(inner(in, i + 1), i + 1), e + 2, c);
                const std::string name = named(l.substr(4, e - 4));
                if (d.name == "image") drawn[name] = std::move(d);
                else if (d.name == "replace") swaps[name] = d.about;
                else if (d.name == "unicode") { std::string u; for (std::string_view rest = d.about; !rest.empty() && !rest.starts_with(".."); ) { const auto n = std::min(rest.find(' '), rest.size()); std::string_view one = rest.substr(0, n); const bool code = one.starts_with("0x") || one.starts_with("U+") || one.starts_with("u+"); if (code) xml::put(u, static_cast<std::uint32_t>(std::strtoul(std::string(one.substr(2)).c_str(), nullptr, 16))); else u += one; rest.remove_prefix(std::min(n + 1, rest.size())); } swaps[name] = u; }
                continue;
            }
            if (const auto t = title(in, i)) {
                const std::string said = trimmed(in[t->words]);
                places.try_emplace(named(said), "#to-" + slug(said));
                std::string shown;
                { Words w; line(said, w, {}); shown = w.plain(); }
                for (const auto& w : waiting) titles[w] = shown;
                i += t->takes - 1;
            }
            waiting.clear();
        }
        nameless_at = 0, counted.clear();
    }
    [[nodiscard]] std::string all(const Lines& in) {
        look(in);
        Page page;
        blocks(in, page, true);
        return page.take();
    }
};

} // namespace

std::string rst(std::string_view text) { return Rst().all(lines(text)); }

} // namespace eemacs::office
