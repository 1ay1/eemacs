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

void inlines(std::string_view s, const Style& st, std::vector<Span>& out, int depth) {
    std::string plain;
    const auto flush = [&] {
        if (!plain.empty()) out.push_back({std::exchange(plain, {}), st.bold, st.italic, false, st.strike, st.link});
    };
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        const auto rest = s.substr(i);
        if (c == '\\' && i + 1 < s.size() && std::ispunct(static_cast<unsigned char>(s[i + 1]))) { plain += s[i + 1]; i += 2; continue; }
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
            if (k + 1 < rest.size() && rest[k + 1] == '(') {
                const auto close = rest.find(')', k + 2);
                if (close != std::string_view::npos) {
                    auto to = trim(rest.substr(k + 2, close - k - 2));
                    if (const auto sp = to.find(' '); sp != std::string_view::npos) to = to.substr(0, sp);
                    flush();
                    Style in = st;
                    in.link = std::string(to);
                    const auto label = rest.substr(image ? 2 : 1, k - (image ? 2 : 1));
                    inlines(image && label.empty() ? to : label, in, out, depth + 1);
                    i += close + 1;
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
            if (!in.empty() && (std::isalpha(static_cast<unsigned char>(in[0])) || in[0] == '/' || in[0] == '!')) {   // HTML: not shown
                if (in.starts_with("br")) plain += ' ';
                i += end + 1;
                continue;
            }
        }
        if ((rest.starts_with("https://") || rest.starts_with("http://")) && (i == 0 || !alnum(s[i - 1])) && st.link.empty()) {
            std::size_t n = 0;
            while (n < rest.size() && !std::isspace(static_cast<unsigned char>(rest[n])) && rest[n] != ')' && rest[n] != '<') ++n;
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

} // namespace

std::vector<Span> inline_spans(std::string_view s) {
    std::vector<Span> out;
    inlines(s, {}, out, 0);
    return out;
}

std::vector<Block> parse(std::string_view text) {
    std::vector<std::string_view> lines;
    for (std::size_t at = 0; at <= text.size();) {
        const auto nl = std::min(text.find('\n', at), text.size());
        lines.push_back(text.substr(at, nl - at));
        at = nl + 1;
    }
    std::vector<Block> out;
    std::string para;   // the lines of the paragraph (or item, quote) being read
    std::optional<Block> open;
    std::vector<int> indents;   // of the items around this one
    const auto close = [&] {
        if (open) {
            open->spans = inline_spans(para);
            if (!open->spans.empty() || open->kind == Block::Kind::item) out.push_back(std::move(*open));
        }
        open.reset();
        para.clear();
    };
    const auto start = [&](Block b, std::string_view s) { close(); open = std::move(b); para = std::string(trim(s)); };
    std::size_t i = 0;
    if (!lines.empty() && trim(lines[0]) == "---")   // front matter
        for (std::size_t k = 1; k < lines.size() && k < 200; ++k)
            if (trim(lines[k]) == "---") { i = k + 1; break; }
    for (; i < lines.size(); ++i) {
        const std::string_view line = lines[i], s = trim(line);
        if (s.starts_with("```") || s.starts_with("~~~")) {
            close();
            Block b{.kind = Block::Kind::code, .marker = {}, .spans = {}, .text = {}, .lang = std::string(trim(s.substr(3))), .rows = {}};
            const auto fence = s.substr(0, 3);
            const auto in = static_cast<std::size_t>(s.data() - line.data());
            for (++i; i < lines.size() && !trim(lines[i]).starts_with(fence); ++i) {
                auto l = lines[i];
                for (std::size_t k = 0; k < in && !l.empty() && l.front() == ' '; ++k) l.remove_prefix(1);
                b.text += (b.text.empty() ? "" : "\n") + std::string(l);
            }
            out.push_back(std::move(b));
            continue;
        }
        if (s.empty()) { close(); continue; }
        if (s.starts_with("<!--")) {
            close();
            while (i < lines.size() && !lines[i].contains("-->")) ++i;
            continue;
        }
        if (s[0] == '#') {
            const auto n = s.find_first_not_of('#');
            if (n != std::string_view::npos && n <= 6 && s[n] == ' ') {
                auto t = trim(s.substr(n));
                while (t.ends_with('#')) t.remove_suffix(1);
                start({.kind = Block::Kind::heading, .level = static_cast<int>(n), .marker = {}, .spans = {}, .text = {}, .lang = {}, .rows = {}}, t);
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
            out.push_back({.kind = Block::Kind::rule, .marker = {}, .spans = {}, .text = {}, .lang = {}, .rows = {}});
            continue;
        }
        if (s.contains('|') && i + 1 < lines.size() && table_rule(lines[i + 1])) {
            close();
            Block b{.kind = Block::Kind::table, .marker = {}, .spans = {}, .text = {}, .lang = {}, .rows = {}};
            for (std::size_t k = i; k < lines.size() && lines[k].contains('|'); ++k) {
                if (k == i + 1) continue;
                b.rows.emplace_back();
                for (const auto cell : cells(lines[k])) b.rows.back().push_back(inline_spans(cell));
                i = std::max(i, k);
            }
            out.push_back(std::move(b));
            if (i + 1 < lines.size() && table_rule(lines[i + 1])) ++i;
            continue;
        }
        if (s[0] == '>') {
            auto t = s.substr(1);
            if (open && open->kind == Block::Kind::quote) para += " " + std::string(trim(t));
            else start({.kind = Block::Kind::quote, .marker = {}, .spans = {}, .text = {}, .lang = {}, .rows = {}}, t);
            continue;
        }
        if (const auto it = item(line)) {
            while (!indents.empty() && it->indent < indents.back()) indents.pop_back();
            if (indents.empty() || it->indent > indents.back() + 1) indents.push_back(it->indent);
            start({.kind = Block::Kind::item, .level = static_cast<int>(indents.size()) - 1, .marker = it->marker, .spans = {}, .text = {}, .lang = {}, .rows = {}}, it->text);
            continue;
        }
        if (!open && line.starts_with("    ") && indents.empty()) {   // indented code
            Block b{.kind = Block::Kind::code, .marker = {}, .spans = {}, .text = std::string(line.substr(4)), .lang = {}, .rows = {}};
            while (i + 1 < lines.size() && lines[i + 1].starts_with("    ")) b.text += "\n" + std::string(lines[++i].substr(4));
            out.push_back(std::move(b));
            continue;
        }
        if (open) para += (lines[i - 1].ends_with("  ") ? "\n" : " ") + std::string(s);
        else {
            if (line[0] != ' ') indents.clear();
            start({.marker = {}, .spans = {}, .text = {}, .lang = {}, .rows = {}}, s);
        }
    }
    close();
    return out;
}

} // namespace eemacs::core::markdown
