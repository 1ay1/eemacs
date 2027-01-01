// eemacs::office — Org's files as Markdown.

#include "kinds.hpp"
#include "markup.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace eemacs::office {

namespace {

constexpr int kDeep = 40;            // lists in lists, bold in italic
constexpr std::size_t kNear = 4000;  // how far away a sign's other end may be

[[nodiscard]] bool letter(char c) { return std::isalpha(static_cast<unsigned char>(c)); }
[[nodiscard]] bool digit(char c) { return c >= '0' && c <= '9'; }
[[nodiscard]] bool gap(char c) { return c == ' ' || c == '\n'; }

/// "#+title: x" is its name, small, and what follows.
struct Keyword { std::string name, value; };
[[nodiscard]] std::optional<Keyword> keyword(std::string_view line) {
    const std::string t = trimmed(line);
    if (!t.starts_with("#+")) return std::nullopt;
    const auto e = t.find_first_of(": ", 2);
    if (e == t.npos) return Keyword{lower(t.substr(2)), ""};
    const auto colon = t.find(':', e);
    if (t[e] == ':' || colon == t.npos || !lower(t).starts_with("#+caption")) return Keyword{lower(t.substr(2, e - 2)), trimmed(std::string_view(t).substr(e + 1))};
    return Keyword{"caption", trimmed(std::string_view(t).substr(colon + 1))};
}

/// A heading's stars; 0 for another line.
[[nodiscard]] std::size_t stars(std::string_view l) {
    const auto n = std::min(l.find_first_not_of('*'), l.size());
    return n > 0 && n < l.size() && l[n] == ' ' ? n : 0;
}

struct Item { std::size_t column = 0, words = 0; long n = 0; bool number = false; };
[[nodiscard]] std::optional<Item> item(std::string_view l) {
    Item i;
    i.column = indent(l);
    std::size_t at = i.column;
    if (at >= l.size()) return std::nullopt;
    if (l[at] == '-' || l[at] == '+' || (l[at] == '*' && at > 0)) ++at;
    else {
        while (at < l.size() && digit(l[at]) && at - i.column < 9) i.n = i.n * 10 + (l[at++] - '0');
        if (at == i.column || at >= l.size() || (l[at] != '.' && l[at] != ')')) return std::nullopt;
        ++at, i.number = true;
    }
    if (at < l.size() && l[at] != ' ') return std::nullopt;
    i.words = std::min(at + 1, l.size());
    return i;
}

[[nodiscard]] bool dated(std::string_view s) { return s.size() >= 10 && digit(s[0]) && digit(s[3]) && s[4] == '-' && digit(s[5]) && s[7] == '-' && digit(s[9]); }

struct Org {
    std::map<std::string, std::string> macros, places;   // what a link names, small, and its anchor
    std::set<std::string, std::less<>> states{"TODO", "DONE"};
    std::string                        title, by, notes;
    int                                depth = 0, made = 0;

    // ── Words ────────────────────────────────────────────────────────────

    [[nodiscard]] std::string words(std::string_view s, const Look& l = {}) { Words w; line(s, w, l); return w.take(); }
    [[nodiscard]] static std::string note_name(std::string_view s) { return language(s).empty() ? "note" : language(s); }

    /// Where a link goes; "" when that is nowhere that can be opened.
    [[nodiscard]] std::string goal(std::string_view t) const {
        if (t.starts_with("file:") || t.starts_with("file+")) t.remove_prefix(t.find(':') + 1);
        else if (t.starts_with("doi:")) return "https://doi.org/" + std::string(t.substr(4));
        else if (web_address(t) > 0) return std::string(t);
        else if (!t.starts_with('.') && !t.starts_with('/') && !t.starts_with('~')) {
            const auto it = places.find(lower(t.starts_with("id:") ? t.substr(3) : t));
            return it == places.end() ? std::string() : "#" + it->second;
        }
        return std::string(t.substr(0, t.find("::")));
    }
    void link(std::string_view in, Words& w, Look l) {
        const auto cut = in.find("][");
        const std::string target = trimmed(in.substr(0, cut)), to = goal(target);
        std::string_view said = cut == in.npos ? std::string_view() : in.substr(cut + 2);
        if (said.empty() && pictured(to)) { w.raw(picture_tag(to, ""), l.link); return; }
        if (const std::string file = trimmed(said); pictured(file) && !file.contains(' ')) { w.raw(picture_tag(goal(file).empty() ? file : goal(file), ""), to); return; }
        l.link = to;
        if (!said.empty()) return line(said, w, l);
        std::string_view name = target;
        if (name.starts_with("file:")) name.remove_prefix(5);
        else if (name.starts_with('*') || name.starts_with('#')) name.remove_prefix(1);
        w.add(name, l);
    }
    [[nodiscard]] std::string filled(const std::string& name, std::string_view args) const {
        const auto it = macros.find(name);
        Lines a;
        for (std::string one; !args.empty() || a.empty();) {   // "a, b\, c"
            std::size_t i = 0;
            one.clear();
            for (; i < args.size() && args[i] != ','; ++i) { if (args[i] == '\\' && i + 1 < args.size() && args[i + 1] == ',') ++i; one += args[i]; }
            a.push_back(trimmed(one));
            args.remove_prefix(std::min(i + 1, args.size()));
        }
        if (it == macros.end() || it->second.starts_with("(eval")) return name == "kbd" ? "~" + joined(a, ", ") + "~" : joined(a, ", ");
        std::string out;
        for (std::size_t i = 0; i < it->second.size(); ++i) {
            if (it->second[i] != '$' || i + 1 >= it->second.size() || !digit(it->second[i + 1])) { out += it->second[i]; continue; }
            const auto n = static_cast<std::size_t>(it->second[++i] - '0');
            if (n > 0 && n <= a.size()) out += a[n - 1];
        }
        return out;
    }

    /// Org's signs in `s`, which may be of several lines.
    void line(std::string_view s, Words& w, const Look& l) {
        if (depth > kDeep) { w.add(s, l); return; }
        ++depth;
        std::string plain;
        const auto flush = [&] { w.add(plain, l); plain.clear(); };
        const auto until = [&](std::size_t from, std::string_view end) { const auto e = s.substr(0, std::min(s.size(), from + kNear)).find(end, from); return e; };
        for (std::size_t i = 0; i < s.size();) {
            const std::string_view rest = s.substr(i);
            const char c = s[i], before = i == 0 ? ' ' : s[i - 1], next = i + 1 < s.size() ? s[i + 1] : ' ';
            if (c == '\n') { if (!plain.empty() || i > 0) plain += ' '; ++i; continue; }
            if (c == '\\') {
                if (next == '\\' && (rest.size() == 2 || rest[2] == '\n')) { plain += '\n'; i += 3; continue; }
                if (next == '(' || next == '[') if (const auto e = until(i + 2, next == '(' ? "\\)" : "\\]"); e != s.npos) { flush(); w.raw(math(s.substr(i + 2, e - i - 2), false)); i = e + 2; continue; }
                std::size_t n = 1;
                while (n < rest.size() && (letter(rest[n]) || (n > 1 && digit(rest[n])))) ++n;
                if (const auto one = sign(rest.substr(1, n - 1)); !one.empty()) { plain += one; i += n + (rest.substr(n).starts_with("{}") ? 2 : 0); continue; }
            } else if (c == '$') {
                const bool two = next == '$';
                const std::size_t from = i + (two ? 2 : 1);
                if (const auto e = until(from, two ? "$$" : "$"); e != s.npos && e > from && (two || (!gap(next) && !std::string_view(".,;").contains(next) && !gap(s[e - 1]) && !digit(before) && (e + 1 >= s.size() || !(letter(s[e + 1]) || digit(s[e + 1])))))) {
                    flush(), w.raw(math(s.substr(from, e - from), false)), i = e + (two ? 2 : 1);
                    continue;
                }
            } else if (c == '[') {
                if (next == '[') if (const auto e = until(i + 2, "]]"); e != s.npos) { flush(); link(s.substr(i + 2, e - i - 2), w, l); i = e + 2; continue; }
                if (rest.starts_with("[fn:")) if (const auto e = closed(rest); e != 0) {
                    const std::string_view in = rest.substr(4, e - 4);
                    const auto colon = in.find(':');
                    std::string name = note_name(in.substr(0, colon));
                    if (colon == 0) name = "here-" + std::to_string(++made);
                    flush();
                    w.raw("[^" + name + "]");
                    if (colon != in.npos) notes += "\n[^" + name + "]: " + words(in.substr(colon + 1)) + "\n";
                    i += e + 1;
                    continue;
                }
                if (rest.starts_with("[cite")) if (const auto e = until(i, "]"); e != s.npos) {
                    std::string who;
                    for (std::size_t at = i; (at = s.find('@', at)) < e; ++at) { std::size_t n = at + 1; while (n < e && (letter(s[n]) || digit(s[n]) || std::string_view("_-:.").contains(s[n]))) ++n; who += (who.empty() ? "" : ", ") + std::string(s.substr(at + 1, n - at - 1)); }
                    plain += "[" + who + "]", i = e + 1;
                    continue;
                }
                if (dated(rest.substr(1))) if (const auto e = until(i, "]"); e != s.npos) { plain += s.substr(i + 1, e - i - 1); i = e + 1; continue; }
            } else if (c == '<') {
                if (next == '<') {
                    const bool radio = rest.starts_with("<<<");
                    const std::size_t n = radio ? 3 : 2;
                    if (const auto e = until(i + n, radio ? ">>>" : ">>"); e != s.npos) {
                        const std::string name = trimmed(s.substr(i + n, e - i - n));
                        flush(), w.raw(anchor("at-" + slug(name)));
                        if (radio) plain += name;
                        i = e + n;
                        continue;
                    }
                }
                if (dated(rest.substr(1))) if (const auto e = until(i, ">"); e != s.npos) { plain += s.substr(i + 1, e - i - 1); i = e + 1; continue; }
                if (const auto n = web_address(rest.substr(1)); n > 0 && n + 1 < rest.size() && rest[n + 1] == '>') { flush(); Look at = l; at.link = rest.substr(1, n); w.add(at.link, at); i += n + 2; continue; }
            } else if (c == '{' && rest.starts_with("{{{")) {
                if (const auto e = until(i, "}}}"); e != s.npos) {
                    const std::string_view in = s.substr(i + 3, e - i - 3);
                    const auto open = in.find('(');
                    flush(), line(filled(lower(trimmed(in.substr(0, open))), open == in.npos ? std::string_view() : in.substr(open + 1, in.rfind(')') == in.npos || in.rfind(')') < open ? in.npos : in.rfind(')') - open - 1)), w, l), i = e + 3;
                    continue;
                }
            } else if (c == '@' && next == '@') { if (const auto e = until(i + 2, "@@"); e != s.npos) { i = e + 2; continue; } }
            else if (c == '-' && next == '-' && before != '-' && l.link.empty()) {
                const auto n = std::min(rest.find_first_not_of('-'), rest.size());
                if (n == 2 || n == 3) { plain += n == 2 ? "–" : "—"; i += n; continue; }
                plain += rest.substr(0, n), i += n;
                continue;
            } else if (c == '.' && rest.starts_with("...")) { plain += "…"; i += 3; continue; }
            else if (c == 's' && rest.starts_with("src_") && !letter(before)) {
                const auto open = rest.substr(0, 200).find('{');
                if (const auto e = open == rest.npos ? s.npos : until(i, "}"); e != s.npos && rest.substr(0, open).find(' ') == rest.npos) { flush(); Look code = l; code.code = true; w.add(s.substr(i + open + 1, e - i - open - 1), code); i = e + 1; continue; }
            } else if ((c == 'h' || c == 'f' || c == 'm') && !letter(before) && l.link.empty()) {
                if (const auto n = web_address(rest); n > 0) { flush(); Look at = l; at.link = rest.substr(0, n); w.add(at.link, at); i += n; continue; }
            } else if ((c == '^' || c == '_') && !gap(before) && i > 0) {
                std::size_t e = 0;   // a^{b}, a_{b}, 10^6; a_b is a name far more often
                if (next == '{') { if (const auto at = until(i, "}"); at != s.npos) e = at; }
                else if (c == '^') { std::size_t n = 1; if (next == '-' || next == '+') ++n; while (n < rest.size() && digit(rest[n])) ++n; if (digit(rest[n - 1])) e = i + n; }
                if (e != 0) { flush(); Look up = l; up.lift = c == '^' ? 1 : -1; const std::size_t from = i + (next == '{' ? 2 : 1); line(s.substr(from, e - from), w, up); i = e + (next == '{' ? 1 : 0); continue; }
            }
            if (std::string_view("*/_=~+").contains(c) && !gap(next) && (gap(before) || std::string_view("-('\"{[").contains(before))) {
                std::size_t e = i + 1;
                while ((e = until(e, std::string_view(&c, 1))) != s.npos && (e == i + 1 || gap(s[e - 1]) || (e + 1 < s.size() && !gap(s[e + 1]) && !std::string_view("-.,;:!?'\")}[]\\").contains(s[e + 1])))) ++e;
                if (e != s.npos) {
                    const std::string_view in = s.substr(i + 1, e - i - 1);
                    Look to = l;
                    flush();
                    if (c == '=' || c == '~') to.code = true, w.add(in, to);
                    else { (c == '*' ? to.bold : c == '/' ? to.italic : c == '_' ? to.under : to.strike) = true; line(in, w, to); }
                    i = e + 1;
                    continue;
                }
            }
            plain += c, ++i;
        }
        flush();
        --depth;
    }
    /// Where the bracket `s` starts with ends; 0 when it doesn't.
    [[nodiscard]] static std::size_t closed(std::string_view s) {
        int open = 0;
        for (std::size_t i = 0; i < std::min(s.size(), kNear); ++i) { if (s[i] == '[') ++open; else if (s[i] == ']' && --open == 0) return i; }
        return 0;
    }

    // ── Blocks ───────────────────────────────────────────────────────────

    [[nodiscard]] std::string apart(const Lines& in, bool cell = false) {
        Page p(cell);
        if (depth <= kDeep) { ++depth; blocks(in, p); --depth; }
        return p.take();
    }
    [[nodiscard]] static std::string code(const Lines& in) {
        std::string out;
        for (const auto& l : in) {   // ",* x" is "* x", kept from being a heading
            const auto at = indent(l);
            const std::string_view t = std::string_view(l).substr(at);
            out += t.starts_with(",*") || t.starts_with(",#+") || t.starts_with(",,") ? l.substr(0, at) + std::string(t.substr(1)) : l;
            out += '\n';
        }
        return out;
    }
    void block(const std::string& kind, const std::string& about, const Lines& in, Page& page) {
        if (kind == "comment" || kind == "export") return;
        if (kind == "src") return page.code(code(in), language(about));
        if (kind == "example") return page.code(code(in));
        if (kind == "verse") { Words w; for (std::size_t i = 0; i < in.size(); ++i) { if (i > 0) w.add("\n"); w.add(std::string(indent(in[i]), ' ')); line(trimmed(in[i]), w, {}); } return page.paragraph(w.take()); }
        const std::string md = apart(in);
        if (md.empty()) return;
        if (kind == "quote") page.block(under(md, "> "));
        else if (kind == "center") page.block("<div align=\"center\">\n\n" + md + "\n</div>");
        else if (kind == "details") page.fold(about.empty() ? "More" : escaped(about), md);
        else if (kind == "note" || kind == "tip" || kind == "important" || kind == "warning" || kind == "caution") page.block(boxed(kind, md));
        else page.block(md);
    }
    void table(const Lines& in, std::size_t& i, Page& page) {
        Rows rows;
        std::string align;
        for (; i < in.size() && in[i].substr(indent(in[i])).starts_with('|'); ++i) {
            const std::string t = trimmed(in[i]);
            if (t.starts_with("|-")) continue;
            std::vector<std::string> row;
            for (std::size_t a = 1; a < t.size();) {
                auto e = a;
                for (bool deep = false; e < t.size() && (t[e] != '|' || deep); ++e) { if (t.compare(e, 2, "[[") == 0) deep = t.find("]]", e) != t.npos; if (t.compare(e, 2, "]]") == 0) deep = false; }
                row.push_back(trimmed(std::string_view(t).substr(a, e - a)));
                a = e + 1;
            }
            // <r10>: how a column is set
            const auto cookie = [](const std::string& c) { return c.size() > 2 && c.front() == '<' && c.back() == '>' && std::ranges::all_of(c.substr(1, c.size() - 2), [](char d) { return digit(d) || d == 'l' || d == 'c' || d == 'r'; }); };
            if (std::ranges::any_of(row, cookie) && std::ranges::all_of(row, [&](const auto& c) { return c.empty() || cookie(c); })) {
                align.clear();
                for (const auto& c : row) align += c.size() > 2 && letter(c[1]) ? c[1] : 'l';
                continue;
            }
            for (auto& c : row) c = words(c);
            if (rows.size() < 20000) rows.push_back(std::move(row));
        }
        page.table(std::move(rows), align);
    }
    void list(const Lines& in, std::size_t& i, Page& page) {
        const std::size_t column = indent(in[i]);
        std::string out;
        long count = 0;
        while (i < in.size()) {
            const auto it = item(in[i]);
            if (!it || it->column != column) break;
            std::string first = trimmed(std::string_view(in[i]).substr(it->words));
            long n = it->number && count == 0 ? it->n : count + 1;
            if (first.starts_with("[@")) { n = std::atol(first.c_str() + 2); const auto e = first.find(']'); first = e == first.npos ? "" : trimmed(std::string_view(first).substr(e + 1)); }
            count = n;
            std::string mark = it->number ? std::to_string(n) + ". " : "- ", box;
            for (const std::string_view b : {"[ ]", "[X]", "[x]", "[-]"}) if (first.starts_with(b) && (first.size() == 3 || first[3] == ' ')) { box = b == "[-]" ? "[ ] " : lower(b) + " "; first = trimmed(std::string_view(first).substr(3)); break; }
            std::string term;
            if (const auto at = (first + " ").find(" :: "); !it->number && at != first.npos) { term = words(first.substr(0, at), Look{.bold = true}); first = at + 4 > first.size() ? "" : trimmed(std::string_view(first).substr(at + 4)); }
            std::size_t e = i + 1;
            for (int empty = 0; e < in.size() && empty < 2; ++e) { if (blank(in[e])) ++empty; else if (indent(in[e]) > column) empty = 0; else break; }
            // one column stays, so that * is still an item in there
            Lines inside = moved(in, i + 1, e, 1);
            const bool gone = i + 1 < in.size() && blank(in[i + 1]);
            if (!first.empty()) { if (gone) inside.insert(inside.begin(), ""); inside.insert(inside.begin(), " " + first); }
            std::string md = apart(inside);
            if (!term.empty()) md = term + (first.empty() ? md.empty() ? "\n" : "\n\n" : " — ") + md;
            out += hung(mark, box + md);
            while (e > i + 1 && blank(in[e - 1])) --e;
            i = e;
            std::size_t to = i;
            while (to < in.size() && blank(in[to])) ++to;
            if (to - i >= 2 || to >= in.size()) break;
            if (const auto more = item(in[to]); more && more->column == column) i = to;
        }
        page.block(out);
    }
    /// Is `l` the start of something, and not more of a paragraph?
    [[nodiscard]] static bool starts(std::string_view l) {
        const std::string_view t = l.substr(indent(l));
        if (t.empty() || t == "#" || t == ":" || t.starts_with("# ") || t.starts_with(": ") || t.starts_with("#+") || t.starts_with('|') || t.starts_with("\\begin{") || l.starts_with("[fn:")) return true;
        return item(l).has_value() || (t.size() >= 5 && t.find_first_not_of('-') == t.npos);
    }
    void blocks(const Lines& in, Page& page) {
        std::set<std::string, std::less<>> open;   // blocks that don't end: looked for once
        std::string caption;
        const auto find = [&](std::size_t from, const std::string& end) {
            if (open.contains(end)) return in.size();
            for (std::size_t e = from; e < in.size(); ++e) if (lower(trimmed(in[e])).starts_with(end)) return e;
            open.insert(end);
            return in.size();
        };
        for (std::size_t i = 0; i < in.size();) {
            const std::string t = trimmed(in[i]);
            if (t.empty() || t == "#" || t.starts_with("# ")) { ++i; continue; }
            if (const auto k = keyword(t)) {
                ++i;
                if (k->name == "caption") caption = k->value;
                if (k->name.starts_with("begin_") || k->name.starts_with("begin:")) {
                    const std::string kind = k->name.substr(6);
                    const std::size_t e = find(i, "#+end" + k->name.substr(5));
                    if (e == in.size()) continue;
                    block(kind, k->value, moved(in, i, e), page);
                    i = e + 1;
                } else continue;
            } else if (t.size() > 2 && t.front() == ':' && t.back() == ':' && !t.contains(' ')) {   // a drawer
                const std::size_t e = find(i + 1, ":end:");
                if (e == in.size()) { ++i; continue; }
                if (const std::string name = lower(t); name != ":properties:" && name != ":logbook:") page.block(apart(moved(in, i + 1, e)));
                i = e + 1;
                continue;
            } else if (t == ":" || t.starts_with(": ")) {
                Lines said;
                for (; i < in.size(); ++i) { const std::string_view l = std::string_view(in[i]).substr(indent(in[i])); if (l != ":" && !l.starts_with(": ")) break; said.emplace_back(l.substr(std::min<std::size_t>(2, l.size()))); }
                page.code(joined(said));
            } else if (t.size() >= 5 && t.find_first_not_of('-') == t.npos) { page.block("---"); ++i; }
            else if (t.starts_with('|')) table(in, i, page);
            else if (t.starts_with("\\begin{") && t.contains('}')) {
                const std::size_t e = find(i, "\\end{" + lower(t.substr(7, t.find('}') - 7)) + "}");
                if (e == in.size()) { page.paragraph(escaped(t)); ++i; continue; }
                page.block(math(joined(moved(in, i, e + 1)), true));
                i = e + 1;
            } else if (in[i].starts_with("[fn:") && in[i].contains(']')) {
                const auto at = in[i].find(']');
                std::size_t e = i + 1;
                for (int empty = 0; e < in.size() && empty < 2 && !in[e].starts_with("[fn:"); ++e) empty = blank(in[e]) ? empty + 1 : 0;
                Lines said = moved(in, i + 1, e);
                said.insert(said.begin(), trimmed(std::string_view(in[i]).substr(at + 1)));
                const std::string md = apart(said);
                page.block("[^" + note_name(std::string_view(in[i]).substr(4, at - 4)) + "]: " + (md.empty() ? md : hung("    ", md).substr(4)));
                i = e;
                continue;
            } else if (item(in[i])) list(in, i, page);
            else if (t.starts_with("SCHEDULED:") || t.starts_with("DEADLINE:") || t.starts_with("CLOSED:")) {
                std::string said;
                for (const auto& [name, plain] : {std::pair{"SCHEDULED:", "Planned "}, {"DEADLINE:", "Due "}, {"CLOSED:", "Closed "}})
                    if (const auto at = t.find(name); at != t.npos) { const auto a = t.find_first_of("<[", at), b = t.find_first_of(">]", at); if (b != t.npos && a < b) said += (said.empty() ? "" : " · ") + std::string(plain) + t.substr(a + 1, b - a - 1); }
                page.paragraph("*" + escaped(said) + "*");
                ++i;
                continue;
            } else if (t.starts_with("CLOCK:")) { ++i; continue; }
            else {
                std::string all = in[i++].substr(indent(in[i - 1]));
                for (; i < in.size() && !starts(in[i]); ++i) all += "\n" + in[i].substr(indent(in[i]));
                page.paragraph(words(all));
            }
            if (!caption.empty()) page.paragraph(words(std::exchange(caption, {}), Look{.italic = true}));
        }
    }

    // ── The file ─────────────────────────────────────────────────────────

    struct Head { std::string state, priority, words, tags; };
    [[nodiscard]] Head head(std::string_view l) const {
        Head h;
        std::string t = trimmed(l.substr(stars(l)));
        if (const auto e = std::min(t.find(' '), t.size()); states.contains(t.substr(0, e))) h.state = t.substr(0, e), t = trimmed(std::string_view(t).substr(e));
        if (t.starts_with("[#") && t.size() > 3 && t[3] == ']') h.priority = t.substr(2, 1), t = trimmed(std::string_view(t).substr(4));
        if (const auto at = t.rfind(" :"); t.ends_with(':') && at != t.npos && at + 3 < t.size() && !t.substr(at + 1).contains(' ')) {
            for (const char c : t.substr(at + 2, t.size() - at - 3)) { if (c == ':') h.tags += ", "; else h.tags += c; }
            t = trimmed(std::string_view(t).substr(0, at));
        }
        h.words = t;
        return h;
    }
    [[nodiscard]] static std::string property(const Lines& in, std::size_t i, std::string_view name) {
        for (std::size_t e = std::min(in.size(), i + 60); ++i < e && stars(in[i]) == 0;) {
            const std::string t = trimmed(in[i]);
            if (lower(t) == ":end:") break;
            if (lower(t).starts_with(name)) return trimmed(std::string_view(t).substr(name.size()));
        }
        return {};
    }
    [[nodiscard]] std::string id(const Lines& in, std::size_t i, const Head& h) const {
        const std::string own = property(in, i, ":custom_id:");
        return own.empty() ? "to-" + slug(h.words) : own;
    }
    /// What has to be known before the first line is read: its words for "to do", its macros, the places it links to.
    void look(const Lines& in) {
        for (const auto& l : in) if (const auto k = keyword(l)) {
            if (k->name == "todo" || k->name == "seq_todo" || k->name == "typ_todo") { for (std::string w; const char c : k->value + " ") { if (c != ' ') { w += c; continue; } w = w.substr(0, w.find('(')); if (!w.empty() && w != "|") states.insert(w); w.clear(); } }
            else if (k->name == "macro") { const auto e = std::min(k->value.find(' '), k->value.size()); macros[lower(k->value.substr(0, e))] = trimmed(std::string_view(k->value).substr(e)); }
            else if (k->name == "title") title += (title.empty() ? "" : " ") + k->value;
            else if (k->name == "subtitle" || k->name == "author" || k->name == "date") { if (!k->value.empty()) by += (by.empty() ? "" : " · ") + k->value; }
        }
        for (std::size_t i = 0; i < in.size(); ++i) {
            for (std::size_t at = 0; (at = in[i].find("<<", at)) != std::string::npos;) { at = in[i].find_first_not_of('<', at); const auto e = in[i].find(">>", at); if (e == std::string::npos) break; const std::string name = trimmed(std::string_view(in[i]).substr(at, e - at)); places.try_emplace(lower(name), "at-" + slug(name)); at = e; }
            if (stars(in[i]) == 0) continue;
            const Head h = head(in[i]);
            const std::string to = id(in, i, h);
            places.try_emplace("*" + lower(h.words), to), places.try_emplace(lower(h.words), to), places.try_emplace("#" + lower(to), to);
            if (const std::string own = property(in, i, ":id:"); !own.empty()) places.try_emplace(lower(own), to);
        }
    }
    [[nodiscard]] std::string all(const Lines& in) {
        look(in);
        Page page;
        page.heading(1, words(title));
        if (!by.empty()) page.paragraph(words(by, Look{.italic = true}));
        for (std::size_t i = 0; i < in.size();) {
            if (const auto level = stars(in[i])) {
                const Head h = head(in[i]);
                std::string said = places.empty() ? "" : anchor(id(in, i, h));
                if (!h.state.empty()) said += "`" + h.state + "` ";
                if (!h.priority.empty()) said += "`" + h.priority + "` ";
                said += words(h.words);
                if (!h.tags.empty()) said += " <sub>" + escaped(h.tags) + "</sub>";
                page.heading(static_cast<int>(std::min<std::size_t>(level + (title.empty() ? 0 : 1), 6)), said);
                ++i;
            }
            std::size_t e = i;
            while (e < in.size() && stars(in[e]) == 0) ++e;
            blocks(Lines(in.begin() + static_cast<std::ptrdiff_t>(i), in.begin() + static_cast<std::ptrdiff_t>(e)), page);
            i = e;
        }
        page.block(notes.empty() ? notes : notes.substr(1));
        return page.take();
    }
};

} // namespace

std::string org(std::string_view text) { return Org().all(lines(text)); }

} // namespace eemacs::office
