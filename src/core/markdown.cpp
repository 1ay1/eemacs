// eemacs::core — markdown.hpp.

#include <eemacs/core/markdown.hpp>

#include <cctype>
#include <algorithm>
#include <optional>
#include <utility>

namespace eemacs::core::markdown {

namespace {

[[nodiscard]] std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
[[nodiscard]] bool alnum(char c) noexcept { return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }

struct Style { bool bold = false, italic = false, strike = false; std::string link; };

[[nodiscard]] std::string lower(std::string_view s) {
    std::string out;
    bool space = false;
    for (const char c : s) {   // (a name is the same however it is spaced and cased)
        if (c == ' ' || c == '\t' || c == '\n') { space = !out.empty(); continue; }
        if (space) out += ' ', space = false;
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}
/// What [name]: lines of the text being read gave (links by name), and its footnotes' names in order.
struct Names { std::vector<std::pair<std::string, std::string>> links; std::vector<std::string> notes; };
thread_local const Names* g_names = nullptr;
[[nodiscard]] const std::string* named(std::string_view label) {
    if (!g_names || label.empty()) return nullptr;
    const std::string key = lower(label);
    for (const auto& [name, to] : g_names->links)
        if (name == key) return &to;
    return nullptr;
}

void utf8(std::string& out, unsigned long c) {
    if (c == 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = 0xFFFD;
    if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) out += static_cast<char>(0xC0 | (c >> 6)), out += static_cast<char>(0x80 | (c & 0x3F));
    else if (c < 0x10000) out += static_cast<char>(0xE0 | (c >> 12)), out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)), out += static_cast<char>(0x80 | (c & 0x3F));
    else out += static_cast<char>(0xF0 | (c >> 18)), out += static_cast<char>(0x80 | ((c >> 12) & 0x3F)), out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)), out += static_cast<char>(0x80 | (c & 0x3F));
}
/// &amp; &#169; &#x2014; at the start of `s`: how long it is (0: none), its character onto `out`.
[[nodiscard]] std::size_t reference(std::string_view s, std::string& out) {
    static constexpr std::pair<std::string_view, unsigned long> kNamed[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"copy", 0xA9}, {"reg", 0xAE}, {"trade", 0x2122},
        {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"lsquo", 0x2018}, {"rsquo", 0x2019},
        {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bull", 0x2022}, {"middot", 0xB7}, {"times", 0xD7}, {"divide", 0xF7}, {"deg", 0xB0},
        {"plusmn", 0xB1}, {"larr", 0x2190}, {"rarr", 0x2192}, {"uarr", 0x2191}, {"darr", 0x2193}, {"harr", 0x2194}, {"check", 0x2713},
        {"le", 0x2264}, {"ge", 0x2265}, {"ne", 0x2260}, {"infin", 0x221E}, {"sect", 0xA7}, {"para", 0xB6}, {"euro", 0x20AC}, {"pound", 0xA3},
        {"yen", 0xA5}, {"cent", 0xA2}, {"micro", 0xB5}, {"shy", 0xAD}, {"ensp", 0x2002}, {"emsp", 0x2003}, {"thinsp", 0x2009}};
    const auto semi = s.find(';');
    if (s.size() < 3 || s[0] != '&' || semi == std::string_view::npos || semi > 10) return 0;
    const auto name = s.substr(1, semi - 1);
    if (name.size() > 1 && name[0] == '#') {
        const bool hex = name[1] == 'x' || name[1] == 'X';
        unsigned long c = 0;
        const auto digits = name.substr(hex ? 2 : 1);
        if (digits.empty()) return 0;
        for (const char d : digits) {
            if (!(hex ? std::isxdigit(static_cast<unsigned char>(d)) : std::isdigit(static_cast<unsigned char>(d)))) return 0;
            c = c * (hex ? 16 : 10) + static_cast<unsigned long>(std::isdigit(static_cast<unsigned char>(d)) ? d - '0' : (std::tolower(static_cast<unsigned char>(d)) - 'a' + 10));
            if (c > 0x10FFFF) c = 0x110000;
        }
        utf8(out, c);
        return semi + 1;
    }
    for (const auto& [n, c] : kNamed)
        if (n == name) { utf8(out, c); return semi + 1; }
    return 0;
}
/// Where </tag> is in `s` from `from`, in letters of either case.
[[nodiscard]] std::size_t closing(std::string_view s, std::string_view tag, std::size_t from) {
    for (std::size_t at = s.find("</", from); at != std::string_view::npos; at = s.find("</", at + 1)) {
        if (at + 2 + tag.size() >= s.size() || s[at + 2 + tag.size()] != '>') continue;
        bool same = true;
        for (std::size_t k = 0; k < tag.size() && same; ++k) same = std::tolower(static_cast<unsigned char>(s[at + 2 + k])) == tag[k];
        if (same) return at;
    }
    return std::string::npos;
}
/// attr="value" (or 'value', or value) in an HTML tag's text.
[[nodiscard]] std::string_view attribute(std::string_view tag, std::string_view name) {
    for (std::size_t at = tag.find(name); at != std::string_view::npos; at = tag.find(name, at + 1)) {
        std::size_t k = at + name.size();
        if ((at > 0 && alnum(tag[at - 1])) || k >= tag.size() || tag[k] != '=') continue;
        ++k;
        if (k < tag.size() && (tag[k] == '"' || tag[k] == '\'')) {
            const auto e = tag.find(tag[k], k + 1);
            return e == std::string_view::npos ? std::string_view() : tag.substr(k + 1, e - k - 1);
        }
        const auto e = std::min(tag.find_first_of(" \t/>", k), tag.size());
        return tag.substr(k, e - k);
    }
    return {};
}

void inlines(std::string_view s, const Style& st, std::vector<Span>& out, int depth) {
    std::string plain;
    const auto flush = [&] {
        if (!plain.empty()) out.push_back({std::exchange(plain, {}), st.bold, st.italic, false, st.strike, st.link});
    };
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        const auto rest = s.substr(i);
        if (c == '\\' && i + 1 < s.size() && std::ispunct(static_cast<unsigned char>(s[i + 1]))) { plain += s[i + 1]; i += 2; continue; }
        if (c == '&') {
            if (const auto n = reference(rest, plain)) { i += n; continue; }
        }
        if (c == '`') {
            std::size_t n = 0;
            while (n < rest.size() && rest[n] == '`') ++n;
            const auto end = rest.find(std::string(n, '`'), n);
            if (end != std::string_view::npos) {
                flush();
                auto code = rest.substr(n, end - n);
                if (code.size() > 2 && code.front() == ' ' && code.back() == ' ') code = code.substr(1, code.size() - 2);
                out.push_back({std::string(code), st.bold, st.italic, true, st.strike, st.link});
                i += end + n;
                continue;
            }
        }
        const bool image = rest.starts_with("![");
        if ((c == '[' || image) && depth < 6) {
            // [text](where "title"), brackets inside text balanced
            std::size_t k = image ? 2 : 1;
            for (int open = 1; k < rest.size(); ++k) {
                if (rest[k] == '\\') { ++k; continue; }
                if (rest[k] == '[') ++open;
                else if (rest[k] == ']' && --open == 0) break;
            }
            const auto label = k < rest.size() ? rest.substr(image ? 2 : 1, k - (image ? 2 : 1)) : std::string_view();
            const auto leads = [&](std::string_view to, std::size_t used) {
                flush();
                if (image) {
                    std::vector<Span> alt;
                    inlines(label, {}, alt, depth + 1);
                    std::string say;
                    for (const auto& a : alt) say += a.text;
                    out.push_back({say.empty() ? std::string(to) : say, st.bold, st.italic, false, st.strike, std::string(to), true});
                } else {
                    Style in = st;
                    in.link = std::string(to);
                    inlines(label, in, out, depth + 1);
                }
                i += used;
            };
            if (k + 1 < rest.size() && rest[k + 1] == '(') {
                // (where "title"): the brackets of where balanced, or all of it in <>
                std::size_t close = k + 2;
                for (int open = 1; close < rest.size(); ++close) {
                    if (rest[close] == '\\') { ++close; continue; }
                    if (rest[close] == '(') ++open;
                    else if (rest[close] == ')' && --open == 0) break;
                }
                if (close < rest.size()) {
                    auto to = trim(rest.substr(k + 2, close - k - 2));
                    if (to.starts_with('<') && to.contains('>')) to = to.substr(1, to.find('>') - 1);
                    else if (const auto sp = to.find_first_of(" \t\n"); sp != std::string_view::npos) to = to.substr(0, sp);
                    leads(to, close + 1);
                    continue;
                }
            }
            if (!image && label.starts_with('^') && g_names && k < rest.size()) {   // a footnote's mark
                const std::string id(label.substr(1));
                const auto at = std::find(g_names->notes.begin(), g_names->notes.end(), id);
                if (at != g_names->notes.end()) {
                    flush();
                    out.push_back({"[" + std::to_string(at - g_names->notes.begin() + 1) + "]", st.bold, st.italic, false, st.strike, "#fn-" + id});
                    i += k + 1;
                    continue;
                }
            }
            if (k < rest.size()) {   // by name: [text][name], [name][], [name]
                std::size_t used = k + 1;
                std::string_view name = label;
                if (k + 1 < rest.size() && rest[k + 1] == '[') {
                    const auto e = rest.find(']', k + 2);
                    if (e != std::string_view::npos) {
                        if (e > k + 2) name = rest.substr(k + 2, e - k - 2);
                        used = e + 1;
                    }
                }
                if (const std::string* to = named(name)) {
                    const std::string where = *to;
                    leads(where, used);
                    continue;
                }
            }
        }
        if (c == '<') {
            const auto end = rest.find('>');
            const auto in = end == std::string_view::npos ? std::string_view() : rest.substr(1, end - 1);
            if (in.starts_with("http://") || in.starts_with("https://")) {
                flush();
                out.push_back({std::string(in), st.bold, st.italic, false, st.strike, std::string(in)});
                i += end + 1;
                continue;
            }
            if (!in.empty() && in.contains('@') && !in.contains(' ') && !in.contains('/') && in.find('.', in.find('@')) != std::string_view::npos) {
                flush();
                out.push_back({std::string(in), st.bold, st.italic, false, st.strike, "mailto:" + std::string(in)});
                i += end + 1;
                continue;
            }
            if (!in.empty() && (std::isalpha(static_cast<unsigned char>(in[0])) || in[0] == '/' || in[0] == '!')) {
                // HTML: a line's end, a key, a picture; any other tag is not shown (what it holds is)
                const auto tag = lower(in.substr(0, in.find_first_of(" \t/>")));
                if (tag == "br") { plain += '\n'; i += end + 1; continue; }
                if (tag == "img") {
                    const auto src = attribute(in, "src"), alt = attribute(in, "alt");
                    if (!src.empty()) { flush(); out.push_back({std::string(alt.empty() ? src : alt), st.bold, st.italic, false, st.strike, std::string(src), true}); }
                    i += end + 1;
                    continue;
                }
                if (tag == "kbd" || tag == "code" || tag == "samp") {
                    const auto close = closing(rest, tag, end);
                    if (close != std::string::npos) {
                        flush();
                        std::string inner;
                        for (std::size_t k = end + 1; k < close;)
                            if (const auto n = reference(rest.substr(k), inner)) k += n; else inner += rest[k++];
                        out.push_back({std::move(inner), st.bold, st.italic, true, st.strike, st.link});
                        i += close + tag.size() + 3;
                        continue;
                    }
                }
                if ((tag == "b" || tag == "strong" || tag == "i" || tag == "em" || tag == "del" || tag == "s") && depth < 6) {
                    const auto close = closing(rest, tag, end);
                    if (close != std::string::npos) {
                        flush();
                        Style in2 = st;
                        if (tag[0] == 'b' || tag == "strong") in2.bold = true;
                        else if (tag[0] == 'i' || tag == "em") in2.italic = true;
                        else in2.strike = true;
                        inlines(rest.substr(end + 1, close - end - 1), in2, out, depth + 1);
                        i += close + tag.size() + 3;
                        continue;
                    }
                }
                if (tag == "a" && depth < 6) {
                    const auto close = closing(rest, "a", end);
                    const auto href = attribute(in, "href");
                    if (close != std::string::npos && !href.empty()) {
                        flush();
                        Style in2 = st;
                        in2.link = std::string(href);
                        inlines(rest.substr(end + 1, close - end - 1), in2, out, depth + 1);
                        i += close + 4;
                        continue;
                    }
                }
                i += end + 1;
                continue;
            }
        }
        if ((rest.starts_with("https://") || rest.starts_with("http://")) && (i == 0 || !alnum(s[i - 1])) && st.link.empty()) {
            std::size_t n = 0;
            while (n < rest.size() && !std::isspace(static_cast<unsigned char>(rest[n])) && rest[n] != ')' && rest[n] != '<' &&
                   !rest.substr(n).starts_with("&gt;") && !rest.substr(n).starts_with("&lt;")) ++n;   // ("&lt;https://json.org&gt;": a server's escaped <...>)
            while (n > 0 && (rest[n - 1] == '.' || rest[n - 1] == ',')) --n;
            flush();
            out.push_back({std::string(rest.substr(0, n)), st.bold, st.italic, false, st.strike, std::string(rest.substr(0, n))});
            i += n;
            continue;
        }
        if ((c == '*' || c == '_' || c == '~') && depth < 6) {
            std::size_t n = 0;
            while (n < rest.size() && rest[n] == c && n < 3) ++n;
            const bool word = c == '_' && i > 0 && alnum(s[i - 1]);   // snake_case isn't emphasis
            const bool opens = n < rest.size() && rest[n] != ' ' && !word && (c != '~' || n == 2);
            const std::string mark(n, c);
            std::size_t end = opens ? rest.find(mark, n) : std::string_view::npos;
            while (end != std::string_view::npos &&
                   (rest[end - 1] == ' ' || (c == '_' && end + n < rest.size() && alnum(rest[end + n])) ||
                    (n < 3 && end + n < rest.size() && rest[end + n] == c && c != '~')))
                end = rest.find(mark, end + (end + n < rest.size() && rest[end + n] == c ? n + 1 : 1));
            if (end != std::string_view::npos && end > n) {
                flush();
                Style in = st;
                if (c == '~') in.strike = true;
                else in.italic = in.italic || n != 2, in.bold = in.bold || n >= 2;
                inlines(rest.substr(n, end - n), in, out, depth + 1);
                i += end + n;
                continue;
            }
            plain.append(n, c);
            i += n;
            continue;
        }
        plain += c;
        ++i;
    }
    flush();
}

[[nodiscard]] std::vector<Span> inline_spans_named(std::string_view s) {
    std::vector<Span> out;
    inlines(s, {}, out, 0);
    return out;
}

struct Item { int indent; std::string marker; std::string_view text; };
/// "  - text", "3. text", "- [x] text"
[[nodiscard]] std::optional<Item> item(std::string_view line) {
    int in = 0;
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) in += line.front() == '\t' ? 4 : 1, line.remove_prefix(1);
    std::size_t n = 0;
    std::string mark;
    if (line.size() >= 2 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ') n = 2, mark = "\u2022";
    else {
        while (n < line.size() && n < 9 && std::isdigit(static_cast<unsigned char>(line[n]))) ++n;
        if (n == 0 || n + 1 >= line.size() || (line[n] != '.' && line[n] != ')') || line[n + 1] != ' ') return std::nullopt;
        mark = std::string(line.substr(0, n)) + ".";
        n += 2;
    }
    auto text = trim(line.substr(n));
    if (text.starts_with("[ ] ")) mark = "\u2610", text.remove_prefix(4);
    else if (text.starts_with("[x] ") || text.starts_with("[X] ")) mark = "\u2611", text.remove_prefix(4);
    return Item{in, mark, text};
}

[[nodiscard]] bool rule(std::string_view s) noexcept {
    s = trim(s);
    if (s.size() < 3 || (s[0] != '-' && s[0] != '*' && s[0] != '_')) return false;
    int n = 0;
    for (const char c : s)
        if (c == s[0]) ++n;
        else if (c != ' ') return false;
    return n >= 3;
}

[[nodiscard]] std::vector<std::string_view> cells(std::string_view s) {
    s = trim(s);
    if (s.starts_with('|')) s.remove_prefix(1);
    if (s.ends_with('|')) s.remove_suffix(1);
    std::vector<std::string_view> out;
    std::size_t at = 0;
    bool code = false;
    for (std::size_t i = 0; i <= s.size(); ++i) {
        if (i < s.size() && s[i] == '`') code = !code;
        if (i == s.size() || (s[i] == '|' && !code && (i == 0 || s[i - 1] != '\\'))) out.push_back(trim(s.substr(at, i - at))), at = i + 1;
    }
    return out;
}
[[nodiscard]] bool table_rule(std::string_view s) noexcept {
    s = trim(s);
    return s.contains('-') && s.contains('|') && s.find_first_not_of("|-: ") == std::string_view::npos;
}


[[nodiscard]] int indent_of(std::string_view line) noexcept {
    int in = 0;
    for (const char c : line) {
        if (c == ' ') ++in; else if (c == '\t') in += 4; else break;
    }
    return in;
}
[[nodiscard]] std::string slug(const std::vector<Span>& spans) {
    std::string out;
    for (const auto& sp : spans)
        for (const char c : sp.text) {
            if (alnum(c) || c == '-' || c == '_') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            else if (c == ' ') out += '-';
        }
    return out;
}

using Lines = std::vector<std::pair<std::string_view, int>>;   // a line and which of the text's it is

/// The blocks of `lines`, onto `out`; `quote`: how many quotes they are in.
void blocks(const Lines& lines, int quote, std::vector<Block>& out) {
    std::string para;   // the lines of the paragraph (or item) being read
    std::optional<Block> open;
    std::vector<int> indents;   // of the items around this one
    const auto close = [&] {
        if (open) {
            open->spans = inline_spans_named(para);
            if (open->kind == Block::Kind::heading) open->anchor = slug(open->spans);
            if (!open->spans.empty() || open->kind == Block::Kind::item) out.push_back(std::move(*open));
        }
        open.reset();
        para.clear();
    };
    const auto make = [&](Block::Kind kind, std::size_t i) {
        Block b;
        b.kind = kind;
        b.line = lines[i].second;
        b.quote = quote;
        return b;
    };
    const auto start = [&](Block b, std::string_view s) { close(); open = std::move(b); para = std::string(trim(s)); };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string_view line = lines[i].first, s = trim(line);
        const int in = indent_of(line);
        const int under = !indents.empty() && in >= 2 ? static_cast<int>(indents.size()) : 0;   // belongs to the item above
        if (s.starts_with("```") || s.starts_with("~~~")) {
            close();
            Block b = make(Block::Kind::code, i);
            const auto ticks = std::min(s.find_first_not_of(s[0]), s.size());
            b.lang = std::string(trim(s.substr(ticks)));
            b.indent = under;
            const auto fence = s.substr(0, ticks);
            const auto pad = static_cast<std::size_t>(s.data() - line.data());
            for (++i; i < lines.size() && !(trim(lines[i].first).starts_with(fence) && trim(lines[i].first).find_first_not_of(fence[0]) == std::string_view::npos); ++i) {
                auto l = lines[i].first;
                for (std::size_t k = 0; k < pad && !l.empty() && l.front() == ' '; ++k) l.remove_prefix(1);
                b.text += (b.text.empty() ? "" : "\n") + std::string(l);
            }
            out.push_back(std::move(b));
            continue;
        }
        if (s.empty()) { close(); continue; }
        if (s.starts_with("<!--")) {
            close();
            while (i < lines.size() && !lines[i].first.contains("-->")) ++i;
            continue;
        }
        if (s[0] == '#') {
            const auto n = s.find_first_not_of('#');
            if (n != std::string_view::npos && n <= 6 && s[n] == ' ') {
                auto t = trim(s.substr(n));
                while (t.ends_with('#')) t.remove_suffix(1);
                Block b = make(Block::Kind::heading, i);
                b.level = static_cast<int>(n);
                start(std::move(b), t);
                close();
                indents.clear();
                continue;
            }
        }
        // a title underlined with === or ---
        if (open && open->kind == Block::Kind::paragraph && s.find_first_not_of(s[0]) == std::string_view::npos && (s[0] == '=' || (s[0] == '-' && s.size() > 1))) {
            open->kind = Block::Kind::heading;
            open->level = s[0] == '=' ? 1 : 2;
            close();
            continue;
        }
        if (rule(s)) {
            close();
            out.push_back(make(Block::Kind::rule, i));
            continue;
        }
        if (s.contains('|') && i + 1 < lines.size() && table_rule(lines[i + 1].first)) {
            close();
            Block b = make(Block::Kind::table, i);
            b.indent = under;
            for (const auto cell : cells(lines[i + 1].first)) b.align += cell.starts_with(':') && cell.ends_with(':') ? 'c' : cell.ends_with(':') ? 'r' : 'l';
            const std::size_t top = i;
            for (std::size_t k = top; k < lines.size() && lines[k].first.contains('|'); ++k) {
                if (k == top + 1) continue;   // the rule under the heading
                b.rows.emplace_back();
                for (const auto cell : cells(lines[k].first)) b.rows.back().push_back(inline_spans_named(cell));
                i = std::max(i, k);
            }
            out.push_back(std::move(b));
            if (i + 1 < lines.size() && table_rule(lines[i + 1].first)) ++i;
            continue;
        }
        if (s[0] == '>') {
            // a quote holds blocks: its lines without their mark, read as a text of their own
            close();
            Lines inner;
            for (; i < lines.size(); ++i) {
                auto t = trim(lines[i].first);
                if (!t.starts_with('>')) break;
                t.remove_prefix(1);
                if (t.starts_with(' ')) t.remove_prefix(1);
                inner.emplace_back(t, lines[i].second);
            }
            --i;
            std::string alert;
            if (!inner.empty()) {
                const auto first = lower(trim(inner[0].first));
                for (const char* a : {"note", "tip", "important", "warning", "caution"})
                    if (first == std::string("[!") + a + "]") alert = a;
                if (!alert.empty()) inner.erase(inner.begin());
            }
            const std::size_t from = out.size();
            blocks(inner, quote + 1, out);
            for (std::size_t k = from; k < out.size(); ++k) {
                if (out[k].kind == Block::Kind::paragraph && out[k].indent == 0) out[k].kind = Block::Kind::quote;
                if (!alert.empty() && out[k].alert.empty() && out[k].quote == quote + 1) out[k].alert = alert;
            }
            continue;
        }
        if (const auto it = item(line)) {
            while (!indents.empty() && it->indent < indents.back()) indents.pop_back();
            if (indents.empty() || it->indent > indents.back() + 1) indents.push_back(it->indent);
            Block b = make(Block::Kind::item, i);
            b.level = static_cast<int>(indents.size()) - 1;
            b.marker = it->marker;
            start(std::move(b), it->text);
            continue;
        }
        if (!open && line.starts_with("    ") && indents.empty()) {   // indented code
            Block b = make(Block::Kind::code, i);
            b.text = std::string(line.substr(4));
            while (i + 1 < lines.size() && lines[i + 1].first.starts_with("    ")) b.text += "\n" + std::string(lines[++i].first.substr(4));
            out.push_back(std::move(b));
            continue;
        }
        if (open) para += (lines[i - 1].first.ends_with("  ") || lines[i - 1].first.ends_with('\\') ? "\n" : " ") + std::string(s);
        else {
            if (line[0] != ' ') indents.clear();
            Block b = make(Block::Kind::paragraph, i);
            b.indent = indents.empty() ? 0 : under;
            start(std::move(b), s);
        }
    }
    close();
}

} // namespace

std::vector<Span> inline_spans(std::string_view s) {
    std::vector<Span> out;
    const Names* const was = std::exchange(g_names, nullptr);
    inlines(s, {}, out, 0);
    g_names = was;
    return out;
}

std::vector<Block> parse(std::string_view text) {
    Lines lines;
    Names names;
    std::vector<std::pair<std::string, std::pair<std::string, int>>> notes;   // a footnote: its name, its text, its line
    bool fenced = false;
    std::string_view fence;
    int n = 0, skip = 0;
    if (trim(text.substr(0, std::min(text.find('\n'), text.size()))) == "---") {   // front matter, if it is closed
        int k = 1;
        for (std::size_t at = std::min(text.find('\n'), text.size()) + 1; at <= text.size() && k < 200; ++k) {
            const auto nl = std::min(text.find('\n', at), text.size());
            if (trim(text.substr(at, nl - at)) == "---") { skip = k + 1; break; }
            at = nl + 1;
        }
    }
    for (std::size_t at = 0; at <= text.size(); ++n) {
        const auto nl = std::min(text.find('\n', at), text.size());
        const auto line = text.substr(at, nl - at), s = trim(line);
        at = nl + 1;
        if (n < skip) continue;
        if (s.starts_with("```") || s.starts_with("~~~")) {
            if (!fenced) fenced = true, fence = s.substr(0, 3);
            else if (s.starts_with(fence)) fenced = false;
        }
        // [name]: where "title"   and   [^name]: a footnote
        if (!fenced && s.starts_with('[') && indent_of(line) < 4) {
            const auto e = s.find("]:");
            if (e != std::string_view::npos && e > 1 && !s.substr(1, e - 1).contains('[')) {
                const auto name = s.substr(1, e - 1);
                auto to = trim(s.substr(e + 2));
                if (name.starts_with('^')) {
                    names.notes.emplace_back(name.substr(1));
                    notes.push_back({std::string(name.substr(1)), {std::string(to), n}});
                    continue;
                }
                if (to.starts_with('<') && to.contains('>')) to = to.substr(1, to.find('>') - 1);
                else if (const auto sp = to.find_first_of(" \t"); sp != std::string_view::npos) to = to.substr(0, sp);
                if (!to.empty()) {
                    names.links.emplace_back(lower(name), std::string(to));
                    continue;
                }
            }
        }
        lines.emplace_back(line, n);
    }
    std::vector<Block> out;
    g_names = &names;
    blocks(lines, 0, out);
    if (!notes.empty()) {
        Block r;
        r.kind = Block::Kind::rule;
        r.line = notes.front().second.second;
        out.push_back(std::move(r));
        int k = 0;
        for (const auto& [name, what] : notes) {
            Block b;
            b.kind = Block::Kind::item;
            b.marker = std::to_string(++k) + ".";
            b.line = what.second;
            b.anchor = "fn-" + name;
            b.spans = inline_spans_named(what.first);
            out.push_back(std::move(b));
        }
    }
    g_names = nullptr;
    return out;
}

} // namespace eemacs::core::markdown
