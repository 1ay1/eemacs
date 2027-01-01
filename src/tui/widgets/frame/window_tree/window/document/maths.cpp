// Document › maths: TeX by maya's typesetter, stacked on rows of its own or as
// plain Unicode within a line.

#include <eemacs/tui/widgets/frame/window_tree/window/document/layout.hpp>

#include <algorithm>

#include <maya/widget/xibe/markdown/tex_math.hpp>

#include <eemacs/tui/face/face.hpp>

namespace eemacs::tui::document {

namespace {

namespace tex = maya::texmath;

[[nodiscard]] const tex::MathPalette& palette() {
    static const tex::MathPalette p{.normal = style(Face::doc_math), .op = style(Face::doc_math_operator), .num = style(Face::font_lock_number),
                                    .rule = style(Face::doc_math_operator), .delim = style(Face::doc_math_operator), .text = style(Face::default_)};
    return p;
}

/// Where the group that opens at `i` ("{", or a single letter or command) ends.
[[nodiscard]] std::size_t group_end(std::string_view s, std::size_t i) {
    if (i >= s.size()) return i;
    if (s[i] == '{') {
        int deep = 0;
        for (std::size_t k = i; k < s.size(); ++k) {
            if (s[k] == '\\') { ++k; continue; }
            if (s[k] == '{') ++deep;
            if (s[k] == '}' && --deep == 0) return k + 1;
        }
        return s.size();
    }
    if (s[i] == '\\') {
        std::size_t k = i + 1;
        while (k < s.size() && ((s[k] | 0x20) >= 'a' && (s[k] | 0x20) <= 'z')) ++k;
        return std::max(k, std::min(i + 2, s.size()));
    }
    std::size_t k = i + 1;
    while (k < s.size() && (static_cast<unsigned char>(s[k]) & 0xC0) == 0x80) ++k;
    return k;
}
[[nodiscard]] std::string_view inside(std::string_view g) {
    return g.size() >= 2 && g.front() == '{' ? g.substr(1, g.size() - (g.back() == '}' ? 2 : 1)) : g;
}

/// `box`'s rows, without the spaces at their ends.
[[nodiscard]] std::string row_text(const tex::Box& b, int r) {
    std::string s;
    for (int c = 0; c < b.cols; ++c) s.append(b.at(r, c).bytes.data(), b.at(r, c).len);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s.substr(std::min(s.find_first_not_of(' '), s.size()));
}

// What the typesetter would stack is written out first; ^ and _ that have no small letters
// are kept as these two (nobody's characters) and named again at the end.
constexpr std::string_view kUp = "\uE0FE", kDown = "\uE0FF";

[[nodiscard]] bool small(std::string_view g, bool up) {
    if (g.empty()) return false;
    for (const char ch : g)
        if (ch != ' ' && (up ? tex::detail::sup_glyph(ch) : tex::detail::sub_glyph(ch)).empty()) return false;
    return true;
}
/// `g` in the small letters the typesetter knows. Written out here: over and under a sum it would stack them.
[[nodiscard]] std::string small_of(std::string_view g, bool up) {
    std::string out;
    for (const char ch : g)
        if (ch != ' ') out += up ? tex::detail::sup_glyph(ch) : tex::detail::sub_glyph(ch);
    return out;
}
/// Whether `g` is a sum, which over a fraction's line needs brackets: a+b does, n(n+1) doesn't.
[[nodiscard]] bool is_sum(std::string_view g) {
    int deep = 0;
    for (const char c : g) {
        if (c == '(' || c == '{') ++deep;
        else if (c == ')' || c == '}') --deep;
        else if (deep == 0 && (c == '+' || c == '-' || c == '=' || c == '/' || c == '\\')) return true;
    }
    return false;
}
[[nodiscard]] bool single(std::string_view g) { return !g.empty() && group_end(g, 0) == g.size() && g.front() != '{'; }

[[nodiscard]] std::string flat(std::string_view s) {
    std::string out;
    const auto skip = [&](std::size_t i) { while (i < s.size() && s[i] == ' ') ++i; return i; };
    const auto held = [](const std::string& g) {   // in brackets unless it is one thing: a number, a name
        const bool one = single(g) || std::ranges::all_of(g, [](char c) { return (c >= '0' && c <= '9') || c == '.'; });
        return one ? "{" + g + "}" : "(" + g + ")";
    };
    for (std::size_t i = 0; i < s.size();) {
        if (s[i] == '\\') {
            const std::size_t e = group_end(s, i);
            const std::string_view name = s.substr(i, e - i);
            if (name == "\\frac" || name == "\\dfrac" || name == "\\tfrac") {
                const std::size_t a = skip(e), ae = group_end(s, a), b = skip(ae), be = group_end(s, b);
                const std::string over = flat(inside(s.substr(a, ae - a)));
                out += (is_sum(over) ? held(over) : over) + "/" + held(flat(inside(s.substr(b, be - b))));
                i = be;
                continue;
            }
            if (name == "\\sqrt" && skip(e) < s.size() && s[skip(e)] != '[') {
                const std::size_t a = skip(e), ae = group_end(s, a);
                out += "\u221a" + held(flat(inside(s.substr(a, ae - a))));
                i = ae;
                continue;
            }
            if (name == "\\left" || name == "\\right") { i = e; if (i < s.size() && s[i] == '.') ++i; continue; }
            if (name == "\\limits" || name == "\\nolimits" || name == "\\displaystyle") { i = e; continue; }
            out += name;
            i = e;
            continue;
        }
        if ((s[i] == '^' || s[i] == '_') && i + 1 < s.size()) {
            const bool up = s[i] == '^';
            const std::size_t a = skip(i + 1), ae = group_end(s, a);
            const std::string_view g = inside(s.substr(a, ae - a));
            if (up && (g == "\\circ" || g == "\\prime")) out += g == "\\circ" ? "\u00b0" : "\u2032";
            else if (small(g, up)) out += small_of(g, up);
            else out += std::string(up ? kUp : kDown) + held(flat(g));
            i = ae;
            continue;
        }
        out += s[i++];
    }
    return out;
}

void replace_all(std::string& s, std::string_view from, std::string_view to) {
    for (std::size_t i = 0; (i = s.find(from, i)) != std::string::npos; i += to.size()) s.replace(i, from.size(), to);
}

/// Whether `tex` closes every group it opens: half a formula would be drawn as another one.
[[nodiscard]] bool whole(std::string_view s) {
    int deep = 0;
    for (std::size_t i = 0; i < s.size() && deep >= 0; ++i) {
        if (s[i] == '\\') ++i;
        else if (s[i] == '{') ++deep;
        else if (s[i] == '}') --deep;
    }
    return deep == 0;
}

} // namespace

std::string inline_math(std::string_view source) {
    if (!whole(source)) return std::string(source);
    const std::string src = flat(source);
    const tex::Box b = tex::typeset(src, palette(), false);
    // (still stacked: a matrix, a sum with limits: its source says it better than one of its rows)
    std::string out = b.rows == 1 ? row_text(b, 0) : tex::linearize(src, palette());
    replace_all(out, kUp, "^");
    replace_all(out, kDown, "_");
    if (out.find_first_not_of(' ') == std::string::npos || out.contains('\\')) return std::string(source);   // (not understood: as it was written)
    return out;
}

std::vector<std::vector<Seg>> display_math(std::string_view source) {
    // lines broken with \\ outside any environment stand under one another
    std::vector<std::string_view> parts;
    int deep = 0;
    std::size_t from = 0;
    for (std::size_t i = 0; i + 1 < source.size(); ++i) {
        if (source[i] == '{') ++deep;
        else if (source[i] == '}') --deep;
        else if (source[i] == '\\') {
            const auto rest = source.substr(i);
            if (rest.starts_with("\\begin")) ++deep;
            else if (rest.starts_with("\\end")) --deep;
            else if (rest.starts_with("\\\\") && deep == 0) parts.push_back(source.substr(from, i - from)), from = i + 2;
            ++i;
        }
    }
    parts.push_back(source.substr(from));
    std::vector<std::vector<Seg>> out;
    const auto as_written = [&] {   // (a command the typesetter doesn't know, or a formula half typed)
        std::vector<std::vector<Seg>> rows;
        for (std::size_t i = 0; i <= source.size();) {
            const std::size_t e = std::min(source.find('\n', i), source.size());
            if (source.substr(i, e - i).find_first_not_of(" \t\r") != std::string_view::npos)
                rows.push_back({{std::string(source.substr(i, e - i)), style(Face::doc_dim)}});
            i = e + 1;
        }
        return rows;
    };
    if (!whole(source)) return as_written();
    for (const auto part : parts) {
        if (part.find_first_not_of(" \t\n") == std::string_view::npos) continue;
        const tex::Box b = tex::typeset(part, palette(), true);
        for (int r = 0; r < b.rows; ++r) {
            std::vector<Seg> row;
            for (int c = 0; c < b.cols; ++c) {
                const auto& cell = b.at(r, c);
                if (cell.len == 0) continue;   // a wide letter's second cell
                if (row.empty() || !(row.back().style == cell.style)) row.push_back({{}, cell.style});
                row.back().text.append(cell.bytes.data(), cell.len);
                if (cell.len == 1 && cell.bytes[0] == '\\' && !source.contains("\\setminus") && !source.contains("\\backslash")) return as_written();
            }
            out.push_back(std::move(row));
        }
    }
    return out;
}

} // namespace eemacs::tui::document
