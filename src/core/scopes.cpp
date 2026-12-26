#include <cctype>
#include <eemacs/core/scopes.hpp>

#include <algorithm>
#include <string_view>

namespace eemacs::core {

namespace {

[[nodiscard]] int indent_of(std::string_view s, int tab) noexcept {
    int n = 0;
    for (char ch : s) {
        if (ch == ' ') ++n;
        else if (ch == '\t') n += tab - n % tab;
        else return n;
    }
    return -1;   // blank line
}

[[nodiscard]] std::string_view trimmed(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

/// A line at the margin that says nothing of nesting: `#if` inside a
/// function, a `# comment`.
[[nodiscard]] bool aside(std::string_view line) noexcept {
    const std::string_view s = trimmed(line);
    return !s.empty() && s.front() == '#' && s.back() != '{';   // (`#main {` opens a rule)
}

/// Can this line be what opens a block?
[[nodiscard]] bool opens(std::string_view line) noexcept {
    const std::string_view s = trimmed(line);
    if (s.empty() || s.size() > 400 || aside(s)) return false;
    if (s.starts_with("//") || s.starts_with("/*") || s.starts_with("*") || s.starts_with("--") || s.starts_with(";")) return false;
    // C++'s access labels sit at the class's own depth: the class is the block
    for (const std::string_view label : {"public:", "private:", "protected:", "signals:", "public slots:", "private slots:"})
        if (s == label) return false;
    return true;
}

} // namespace

std::vector<int> scope_lines(const Document& d, int line, int tab) {
    const int n = d.line_count();
    std::vector<int> out;
    if (line <= 0 || line >= n) return out;
    tab = std::max(1, tab);
    // how deep `line` is; a blank line is as deep as the code after it
    int limit = -1;
    for (int li = line, k = 0; li < n && k < 200 && limit < 0; ++li, ++k)
        if (!aside(d.line(li))) limit = indent_of(d.line(li), tab);
    // walking up, each line shallower than everything under it opens a block around `line`
    for (int li = line - 1, walked = 0; li >= 0 && limit > 0 && walked < 5000; --li, ++walked) {
        const std::string_view s = d.line(li);
        const int ind = indent_of(s, tab);
        if (ind < 0 || ind >= limit || !opens(s)) continue;
        int head = li;
        if (trimmed(s) == "{")   // a brace on a line of its own: the line it follows says what it opens
            for (int up = li - 1; up >= 0 && up >= li - 12; --up) {
                const int above = indent_of(d.line(up), tab);
                if (above < 0 || above > ind) continue;   // (a long signature's other lines)
                if (above == ind && opens(d.line(up))) head = up;
                break;
            }
        out.push_back(head);
        limit = ind;
    }
    std::ranges::reverse(out);
    return out;
}

std::vector<int> sticky_lines(const Document& d, int first, int tab, int most) {
    std::vector<int> rows;
    for (int pass = 0; pass < 8; ++pass) {
        // the first line not under the pinned rows says which blocks they are
        std::vector<int> chain = scope_lines(d, first + static_cast<int>(rows.size()), tab);
        std::size_t keep = 0;   // a line is pinned once it has scrolled under the rows before it
        while (keep < chain.size() && keep < static_cast<std::size_t>(std::max(0, most)) && chain[keep] < first + static_cast<int>(keep)) ++keep;
        chain.resize(keep);
        if (chain == rows) break;
        const bool fewer = chain.size() < rows.size();   // a block ended under the rows: its line lets go
        rows = std::move(chain);
        if (fewer) break;
    }
    return rows;
}

std::string scope_name(std::string_view line) {
    const std::string_view s = trimmed(line);
    if (s.empty() || s.size() > 400) return {};
    const auto word_at = [&](std::size_t i) {   // the name that starts at i: letters, digits, _ $ and :: . ~ inside it
        std::size_t e = i;
        while (e < s.size() && (std::isalnum(static_cast<unsigned char>(s[e])) || s[e] == '_' || s[e] == '$' || s[e] == '~' ||
                                static_cast<unsigned char>(s[e]) >= 0x80 ||
                                ((s[e] == ':' || s[e] == '.') && e + 1 < s.size() && e > i &&
                                 (std::isalnum(static_cast<unsigned char>(s[e + 1])) || s[e + 1] == '_' || s[e + 1] == ':' || s[e + 1] == '~'))))
            ++e;
        return s.substr(i, e - i);
    };
    const auto first_word = word_at(0);
    for (const std::string_view k : {"if", "else", "elif", "for", "foreach", "while", "do", "switch", "case", "try", "catch", "except", "finally",
                                     "with", "match", "loop", "unless", "until", "when", "return", "default", "begin", "then", "elsif", "rescue"})
        if (first_word == k) return {};
    // a word that says what follows is being defined, and its name
    static constexpr std::string_view kDefines[] = {"def", "class", "struct", "enum", "union", "interface", "trait", "impl", "module", "namespace",
                                                    "fn", "func", "function", "fun", "sub", "proc", "macro", "type", "object", "record",
                                                    "defun", "defmacro", "defsubst", "defmodule", "protocol", "extension"};
    for (std::size_t i = 0; i < s.size();) {
        while (i < s.size() && !(std::isalpha(static_cast<unsigned char>(s[i])) || s[i] == '_')) {
            if (s[i] == '(' && i > 0 && s[0] != '(') break;   // past the parameters nothing names it
            if (s[i] == '=' || s[i] == '"' || s[i] == '\'') return {};
            ++i;
        }
        if (i >= s.size() || s[i] == '(') break;
        const auto w = word_at(i);
        if (w.empty()) break;
        const std::size_t after = i + w.size();
        for (const std::string_view k : kDefines)
            if (w == k) {
                std::size_t j = after;
                while (j < s.size() && (s[j] == ' ' || s[j] == '\t' || s[j] == '*' || s[j] == '&')) ++j;
                if (j < s.size() && s[j] == '(' && k != "defun" && k != "defmacro") break;   // `function (` names nothing
                if (const auto name = word_at(j); !name.empty() && name != "class") return std::string(name);
            }
        i = after;
    }
    // C and its kin: the name before the parameters, when the line is a definition's
    const auto paren = s.find('(');
    if (paren == std::string_view::npos || paren == 0 || s.find('=') < paren) return {};
    if (s.back() != '{' && s.back() != ')' && s.back() != ':') return {};   // (a call broken over lines ends in `(` or a comma)
    std::size_t e = paren;
    while (e > 0 && s[e - 1] == ' ') --e;
    std::size_t b = e;
    while (b > 0 && (std::isalnum(static_cast<unsigned char>(s[b - 1])) || s[b - 1] == '_' || s[b - 1] == ':' || s[b - 1] == '~' || s[b - 1] == '$')) --b;
    if (b == e) return {};
    const std::string_view name = s.substr(b, e - b);
    for (const std::string_view k : {"if", "for", "while", "switch", "catch", "return", "sizeof", "new", "delete", "throw", "operator", "requires", "noexcept", "decltype", "alignas"})
        if (name == k) return {};
    return std::string(name);
}

std::string scope_path(const Document& d, int line, int tab) {
    std::string out;
    const auto add = [&](int li) {
        if (li < 0 || li >= d.line_count()) return;
        if (const std::string n = scope_name(d.line(li)); !n.empty()) out += (out.empty() ? "" : " \u203A ") + n;
    };
    for (const int li : scope_lines(d, line, tab)) add(li);
    // on the line that opens a definition, that one too
    // (one it does open: what follows it is deeper, or it ends in the brace)
    if (line >= 0 && line < d.line_count() && opens(d.line(line))) {
        const std::string_view s = trimmed(d.line(line));
        const int own = indent_of(d.line(line), std::max(1, tab));
        int next = -1;
        for (int li = line + 1, k = 0; li < d.line_count() && k < 50 && next < 0; ++li, ++k)
            if (!trimmed(d.line(li)).empty() && !aside(d.line(li))) next = indent_of(d.line(li), std::max(1, tab));
        if (!s.empty() && (s.back() == '{' || next > own)) add(line);
    }
    return out;
}

} // namespace eemacs::core
