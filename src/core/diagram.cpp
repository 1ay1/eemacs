// eemacs::core — Mermaid's diagrams as SVG: which kind a text is, and what the
// kinds share (diagram_detail.hpp): reading lines, colours, labels, the canvas.

#include "diagram_detail.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

namespace eemacs::core {

namespace diagram {

namespace {

[[nodiscard]] bool space(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

/// Helvetica's advances for ' '..'~', in thousandths of the size: near enough to
/// any sans-serif when nobody can measure the real one.
constexpr std::array<short, 95> kWidths{
    278, 278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556, 556, 556, 556, 556, 556,
    556, 556, 278, 278, 584, 584, 584, 556, 1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
    667, 778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556, 333, 556, 556, 500, 556, 556, 278, 556,
    556, 222, 222, 500, 222, 833, 556, 556, 556, 556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584};

/// The code point at `i`, moved past it; U+FFFD for bytes that are no UTF-8.
[[nodiscard]] char32_t next_char(std::string_view s, std::size_t& i) noexcept {
    const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned c = byte(i++);
    if (c < 0x80) return c;
    const int more = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
    if (more == 0 || i + static_cast<std::size_t>(more) > s.size()) return 0xFFFD;
    char32_t cp = c & (0x3Fu >> more);
    for (int k = 0; k < more; ++k) {
        const unsigned b = byte(i + static_cast<std::size_t>(k));
        if ((b & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (b & 0x3F);
    }
    if ((more == 2 && cp < 0x800) || (more == 3 && cp < 0x10000) || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) return 0xFFFD;
    i += static_cast<std::size_t>(more);
    return cp;
}

void add_utf8(std::string& out, char32_t c) {
    if (c < 0x20 || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return;
    const auto byte = [&](char32_t b) { out += static_cast<char>(static_cast<unsigned char>(b)); };
    if (c < 0x80) byte(c);
    else if (c < 0x800) byte(0xC0 | (c >> 6)), byte(0x80 | (c & 0x3F));
    else if (c < 0x10000) byte(0xE0 | (c >> 12)), byte(0x80 | ((c >> 6) & 0x3F)), byte(0x80 | (c & 0x3F));
    else byte(0xF0 | (c >> 18)), byte(0x80 | ((c >> 12) & 0x3F)), byte(0x80 | ((c >> 6) & 0x3F)), byte(0x80 | (c & 0x3F));
}

/// `#35;` `#quot;` (Mermaid's) and `&amp;` (HTML's) at `i`: what it stands for, and `i` past it.
[[nodiscard]] bool entity(std::string_view s, std::size_t& i, std::string& out) {
    const auto semi = s.find(';', i);
    if (semi == std::string_view::npos || semi - i > 9 || semi - i < 2) return false;
    auto name = s.substr(i + 1, semi - i - 1);
    if (s[i] == '&' && name.front() == '#') name.remove_prefix(1);
    unsigned v = 0;
    const bool hex = name.size() > 1 && (name[0] == 'x' || name[0] == 'X');
    const auto digits = hex ? name.substr(1) : name;
    if (const auto [p, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), v, hex ? 16 : 10);
        ec == std::errc{} && p == digits.data() + digits.size()) {
        add_utf8(out, v);
        i = semi + 1;
        return true;
    }
    constexpr std::array<std::pair<std::string_view, std::string_view>, 18> kNames{{
        {"quot", "\""}, {"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"apos", "'"}, {"nbsp", " "}, {"hearts", "♥"}, {"infin", "∞"}, {"copy", "©"},
        {"reg", "®"}, {"trade", "™"}, {"larr", "←"}, {"rarr", "→"}, {"uarr", "↑"}, {"darr", "↓"}, {"check", "✓"}, {"bull", "•"}, {"hellip", "…"}}};
    for (const auto& [n, to] : kNames)
        if (n == name) {
            out += to;
            i = semi + 1;
            return true;
        }
    return false;
}

/// "fa:fa-car Go": the icon fonts of a web page are not here, so the word stands alone.
[[nodiscard]] std::string without_icons(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        const auto rest = s.substr(i);
        const bool starts = i == 0 || space(s[i - 1]) || s[i - 1] == '>';
        std::size_t n = 0;
        for (const std::string_view p : {"fa:fa-", "fab:fa-", "fas:fa-", "far:fa-", "fal:fa-", "fad:fa-"})
            if (starts && rest.starts_with(p)) n = p.size();
        if (n == 0) { out += s[i++]; continue; }
        i += n;
        while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '-')) ++i;
        while (i < s.size() && s[i] == ' ') ++i;
    }
    return out;
}

} // namespace

// ── reading ─────────────────────────────────────────────────────────────────

void Box::take(const Box& o) noexcept {
    const double r = std::max(right(), o.right()), b = std::max(bottom(), o.bottom());
    x = std::min(x, o.x), y = std::min(y, o.y);
    w = r - x, h = b - y;
}

std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && space(s.front())) s.remove_prefix(1);
    while (!s.empty() && space(s.back())) s.remove_suffix(1);
    return s;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return out;
}

std::string unquote(std::string_view s) {
    s = trim(s);
    if (s.size() >= 2 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front()) s = s.substr(1, s.size() - 2);
    else if (!s.empty() && s.front() == '"') s.remove_prefix(1);   // still being typed
    return std::string(s);
}

std::optional<std::string_view> after_word(std::string_view s, std::string_view w) noexcept {
    if (!s.starts_with(w)) return std::nullopt;
    s.remove_prefix(w.size());
    if (!s.empty() && !space(s.front())) return std::nullopt;
    return trim(s);
}

std::vector<std::string> split(std::string_view s, char at) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (const char c : s) {
        if (c == '"') quoted = !quoted;
        if (c == at && !quoted) out.emplace_back(trim(cur)), cur.clear();
        else cur += c;
    }
    out.emplace_back(trim(cur));
    return out;
}

std::optional<double> number(std::string_view s) noexcept {
    s = trim(s);
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    double v = 0;
    const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (s.empty() || ec != std::errc{} || p != s.data() + s.size() || !std::isfinite(v) || std::abs(v) > 1e15) return std::nullopt;
    return v;
}

void Problem::at(int no, std::string_view line) {
    if (!text.empty()) return;
    std::string shown;
    for (std::size_t i = 0; i < line.size() && i < 48;) add_utf8(shown, next_char(line, i));
    if (shown.size() < line.size()) shown += "…";
    text = "Line " + std::to_string(no) + " can't be read: " + shown;
}

// ── colours ─────────────────────────────────────────────────────────────────

std::optional<Rgb> parse_colour(std::string_view s) {
    s = trim(s);
    if (s.starts_with('#')) {
        s.remove_prefix(1);
        std::array<int, 8> d{};
        if (s.size() != 3 && s.size() != 4 && s.size() != 6 && s.size() != 8) return std::nullopt;
        for (std::size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            d[i] = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d[i] < 0) return std::nullopt;
        }
        if (s.size() < 6) return Rgb{d[0] * 17.0, d[1] * 17.0, d[2] * 17.0};
        return Rgb{d[0] * 16.0 + d[1], d[2] * 16.0 + d[3], d[4] * 16.0 + d[5]};
    }
    const std::string low = lower(s);
    if (low.starts_with("rgb")) {
        const auto open = low.find('('), close = low.find(')');
        if (open == std::string::npos || close == std::string::npos || close < open) return std::nullopt;
        const auto parts = split(std::string_view(low).substr(open + 1, close - open - 1), ',');
        if (parts.size() < 3) return std::nullopt;
        std::array<double, 3> v{};
        for (std::size_t i = 0; i < 3; ++i) {
            const auto n = number(parts[i]);
            if (!n) return std::nullopt;
            v[i] = std::clamp(*n, 0.0, 255.0);
        }
        return Rgb{v[0], v[1], v[2]};
    }
    struct Named { std::string_view name; unsigned rgb; };
    constexpr std::array<Named, 62> kNamed{{
        {"white", 0xffffff}, {"black", 0x000000}, {"red", 0xff0000}, {"green", 0x008000}, {"blue", 0x0000ff}, {"yellow", 0xffff00},
        {"orange", 0xffa500}, {"purple", 0x800080}, {"pink", 0xffc0cb}, {"gray", 0x808080}, {"grey", 0x808080}, {"cyan", 0x00ffff},
        {"aqua", 0x00ffff}, {"magenta", 0xff00ff}, {"fuchsia", 0xff00ff}, {"lime", 0x00ff00}, {"navy", 0x000080}, {"teal", 0x008080},
        {"olive", 0x808000}, {"maroon", 0x800000}, {"silver", 0xc0c0c0}, {"brown", 0xa52a2a}, {"gold", 0xffd700}, {"indigo", 0x4b0082},
        {"violet", 0xee82ee}, {"coral", 0xff7f50}, {"salmon", 0xfa8072}, {"tomato", 0xff6347}, {"crimson", 0xdc143c}, {"khaki", 0xf0e68c},
        {"beige", 0xf5f5dc}, {"ivory", 0xfffff0}, {"lavender", 0xe6e6fa}, {"plum", 0xdda0dd}, {"orchid", 0xda70d6}, {"tan", 0xd2b48c},
        {"wheat", 0xf5deb3}, {"turquoise", 0x40e0d0}, {"skyblue", 0x87ceeb}, {"steelblue", 0x4682b4}, {"royalblue", 0x4169e1},
        {"dodgerblue", 0x1e90ff}, {"lightblue", 0xadd8e6}, {"lightgreen", 0x90ee90}, {"lightyellow", 0xffffe0}, {"lightgray", 0xd3d3d3},
        {"lightgrey", 0xd3d3d3}, {"lightpink", 0xffb6c1}, {"lightcyan", 0xe0ffff}, {"darkblue", 0x00008b}, {"darkgreen", 0x006400},
        {"darkred", 0x8b0000}, {"darkorange", 0xff8c00}, {"darkgray", 0xa9a9a9}, {"darkgrey", 0xa9a9a9}, {"forestgreen", 0x228b22},
        {"seagreen", 0x2e8b57}, {"slategray", 0x708090}, {"hotpink", 0xff69b4}, {"palegreen", 0x98fb98}, {"aliceblue", 0xf0f8ff},
        {"whitesmoke", 0xf5f5f5}}};
    for (const auto& n : kNamed)
        if (n.name == low) return Rgb{static_cast<double>(n.rgb >> 16), static_cast<double>((n.rgb >> 8) & 255), static_cast<double>(n.rgb & 255)};
    return std::nullopt;
}

namespace {

[[nodiscard]] std::string hex(const Rgb& c) {
    std::string out = "#";
    for (const double v : {c.r, c.g, c.b}) {
        const int n = static_cast<int>(std::lround(std::clamp(v, 0.0, 255.0)));
        out += "0123456789abcdef"[n / 16];
        out += "0123456789abcdef"[n % 16];
    }
    return out;
}

[[nodiscard]] double light(std::string_view s) {
    const Rgb c = parse_colour(s).value_or(Rgb{});
    const auto f = [](double v) { v /= 255; return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b);
}

} // namespace

std::string mix(std::string_view a, std::string_view b, double t) {
    const auto x = parse_colour(a), y = parse_colour(b);
    if (!x || !y) return std::string(x ? a : b);
    return hex({x->r + (y->r - x->r) * t, x->g + (y->g - x->g) * t, x->b + (y->b - x->b) * t});
}

double contrast(std::string_view a, std::string_view b) {
    const double x = light(a), y = light(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

std::string ink_on(std::string_view fill, const FigureStyle& st) {
    if (contrast(st.ink, fill) >= 4.5) return st.ink;
    return contrast("#111318", fill) >= contrast("#ffffff", fill) ? "#111318" : "#ffffff";
}

std::string readable(std::string_view tone, std::string_view ground, const FigureStyle& st) {
    std::string c(tone);
    for (int i = 1; i <= 8 && contrast(c, ground) < 4.5; ++i) c = mix(tone, st.ink, i / 8.0);
    return c;
}

void Css::read(std::string_view props) {
    // commas part the properties, but also a dash's lengths and rgb()'s numbers
    std::string cur;
    int depth = 0;
    const auto take = [&] {
        const auto colon = cur.find(':');
        if (colon != std::string::npos) {
            const std::string k = lower(trim(std::string_view(cur).substr(0, colon)));
            auto val = trim(std::string_view(cur).substr(colon + 1));
            if (const auto bang = val.find('!'); bang != std::string_view::npos) val = trim(val.substr(0, bang));
            const auto colour = [&](std::string& to) {
                if (parse_colour(val)) to = std::string(val);
                else if (val == "none" || val == "transparent") to = "none";
            };
            if (k == "fill" || k == "background" || k == "background-color") colour(fill);
            else if (k == "stroke") colour(stroke);
            else if (k == "color") colour(color);
            else if (k == "stroke-width") {
                if (val.ends_with("px")) val.remove_suffix(2);
                if (const auto n = number(val)) width = std::clamp(*n, 0.0, 8.0);
            } else if (k == "stroke-dasharray") {
                if (std::ranges::all_of(val, [](char c) { return (c >= '0' && c <= '9') || c == ' ' || c == ',' || c == '.'; })) dash = std::string(val);
            } else if (k == "font-weight") bold = val == "bold" || val == "bolder" || number(val).value_or(0) >= 600;
            else if (k == "font-style") italic = val == "italic";
        }
        cur.clear();
    };
    for (std::size_t i = 0; i < props.size(); ++i) {
        const char c = props[i];
        if (c == '\\' && i + 1 < props.size() && props[i + 1] == ',') { cur += ','; ++i; continue; }   // Mermaid's escaped comma
        if (c == '(') ++depth;
        if (c == ')') --depth;
        if ((c == ',' || c == ';') && depth <= 0) {
            // "stroke-dasharray: 5,5": the comma belongs to the value when no new property follows
            const auto rest = props.substr(i + 1);
            const auto colon = rest.find(':'), comma = rest.find(',');
            if (c == ',' && cur.find("dasharray") != std::string::npos && (colon == std::string_view::npos || comma < colon)) cur += ' ';
            else take();
        } else cur += c;
    }
    take();
}

void Css::over(const Css& o) {
    if (!o.fill.empty()) fill = o.fill;
    if (!o.stroke.empty()) stroke = o.stroke;
    if (!o.color.empty()) color = o.color;
    if (!o.dash.empty()) dash = o.dash;
    if (o.width > 0) width = o.width;
    bold = bold || o.bold, italic = italic || o.italic;
}

// ── text ────────────────────────────────────────────────────────────────────

double text_width(const FigureStyle& st, std::string_view s, double px, bool bold) {
    if (s.empty()) return 0;
    if (st.measure) {
        const double w = static_cast<double>(st.measure(s, static_cast<float>(px), bold));
        return std::isfinite(w) ? std::clamp(w, 0.0, 1e5) : 0;
    }
    double em = 0;
    for (std::size_t i = 0; i < s.size();) {
        const char32_t c = next_char(s, i);
        if (c >= 32 && c < 127) em += kWidths[c - 32] / 1000.0;
        else if (c >= 0x1F000) em += 1.3;
        else if (c >= 0x2E80 && c < 0xFFFD) em += 1.0;
        else if (c >= 0x2190 && c < 0x2E80) em += 0.95;
        else if (c == 0x200D || (c >= 0x0300 && c < 0x0370)) em += 0;
        else em += 0.6;
    }
    return em * px * (bold ? 1.08 : 1.02);
}

Label label(const FigureStyle& st, std::string_view raw, double px, double most, bool bold) {
    Label out;
    out.px = px;
    raw = trim(raw).substr(0, 4000);
    bool markdown = false;
    if (raw.size() >= 2 && raw.front() == '`' && raw.back() == '`') markdown = true, raw = trim(raw.substr(1, raw.size() - 2));
    const std::string text = without_icons(raw);
    if (trim(text).empty()) return out;

    // first runs of one look, line by line
    std::vector<std::vector<Run>> hard(1);
    Run cur{.bold = bold};
    const auto flush = [&] { if (!cur.text.empty()) hard.back().push_back(cur), cur.text.clear(); };
    const auto newline = [&] { flush(); hard.emplace_back(); };
    bool md_bold = false, md_it = false;
    int tag_bold = 0, tag_it = 0;
    const auto look = [&](auto&& change) { flush(); change(); cur.bold = bold || md_bold || tag_bold > 0; cur.italic = md_it || tag_it > 0; };
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '\n') { newline(); ++i; continue; }
        if (c == '\\' && i + 1 < text.size() && text[i + 1] == 'n') { newline(); i += 2; continue; }
        if ((c == '#' || c == '&') && entity(text, i, cur.text)) continue;
        if (c == '<') {
            const auto end = text.find('>', i);
            if (end != std::string::npos && end - i < 80) {
                std::string tag = lower(std::string_view(text).substr(i + 1, end - i - 1));
                const bool closes = tag.starts_with('/');
                if (closes) tag.erase(0, 1);
                tag = tag.substr(0, tag.find_first_of(" /"));
                bool known = true;
                if (tag == "br") newline();
                else if (tag == "b" || tag == "strong") look([&] { tag_bold += closes ? -1 : 1; });
                else if (tag == "i" || tag == "em") look([&] { tag_it += closes ? -1 : 1; });
                else if (tag == "p" || tag == "div" || tag == "li") { if (closes) newline(); }
                else known = tag == "u" || tag == "span" || tag == "small" || tag == "sub" || tag == "sup" || tag == "code" || tag == "center" || tag == "font"
                          || tag == "a" || tag == "ul" || tag == "big" || tag == "s" || tag == "h1" || tag == "h2" || tag == "h3" || tag == "h4" || tag == "img";
                if (known) { i = end + 1; continue; }
            }
        }
        if (markdown && (c == '*' || c == '_')) {
            const bool two = i + 1 < text.size() && text[i + 1] == c;
            // a_name keeps its underscore: only at a word's edge does it mean emphasis
            const bool inside = c == '_' && i > 0 && i + 1 < text.size() && !space(text[i - 1]) && !space(text[i + 1]) && !(two ? md_bold : md_it);
            if (!inside) {
                look([&] { (two ? md_bold : md_it) ^= true; });
                i += two ? 2 : 1;
                continue;
            }
        }
        if (c == '\t' || c == '\r') cur.text += ' ';
        else cur.text += c;
        ++i;
    }
    flush();
    while (hard.size() > 1 && hard.back().empty()) hard.pop_back();

    // then words, wrapped
    const double sp = text_width(st, " ", px, bold);
    for (const auto& line : hard) {
        if (out.lines.size() > 60) break;
        out.lines.emplace_back();
        double x = 0;
        const auto add = [&](std::string_view word, const Run& r, bool gap) {
            auto& l = out.lines.back();
            std::string t = gap && !l.empty() ? " " : "";
            t += word;
            if (!l.empty() && l.back().bold == r.bold && l.back().italic == r.italic) l.back().text += t;
            else l.push_back({t, r.bold, r.italic});
        };
        bool gap = false;
        for (const auto& r : line) {
            for (std::size_t i = 0; i < r.text.size();) {
                if (r.text[i] == ' ') { gap = true; ++i; continue; }
                const auto e = std::min(r.text.find(' ', i), r.text.size());
                const auto word = std::string_view(r.text).substr(i, e - i);
                const double w = text_width(st, word, px, r.bold);
                if (most > 0 && gap && x > 0 && x + sp + w > most) {
                    out.lines.emplace_back();
                    x = 0;
                    gap = false;
                }
                add(word, r, gap);
                x += w + (gap && x > 0 ? sp : 0);
                gap = false;
                i = e;
            }
        }
    }
    for (const auto& l : out.lines) {
        double w = 0;
        for (const auto& r : l) w += text_width(st, r.text, px, r.bold);
        out.w = std::max(out.w, w);
    }
    out.h = len(out.lines) * px * 1.4;
    return out;
}

std::string plain(std::string_view raw) {
    std::string out;
    for (const auto& l : label(FigureStyle{}, raw, 14).lines) {
        if (!out.empty()) out += ' ';
        for (const auto& r : l) out += r.text;
    }
    return out;
}

std::string fitted(const FigureStyle& st, std::string_view s, double px, double most, bool bold) {
    if (text_width(st, s, px, bold) <= most) return std::string(s);
    std::string out;
    double w = text_width(st, "…", px, bold);
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t from = i;
        (void)next_char(s, i);
        w += text_width(st, s.substr(from, i - from), px, bold);
        if (w > most) break;
        out += s.substr(from, i - from);
    }
    return std::string(trim(out)) + "…";
}

// ── the canvas ──────────────────────────────────────────────────────────────

std::string num(double v) {
    if (!std::isfinite(v)) v = 0;
    v = std::round(v * 100) / 100;
    if (v == 0) v = 0;   // no "-0"
    std::array<char, 40> buf{};
    const auto [p, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), v);
    return ec == std::errc{} ? std::string(buf.data(), p) : "0";
}

std::string escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (std::size_t i = 0; i < s.size();) {
        const char32_t c = next_char(s, i);
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (c == '\t' || c == '\n') out += ' ';
        else if (c != 0xFFFE && c != 0xFFFF && c != 0x7F) add_utf8(out, c);
    }
    return out;
}

Figure failed(std::string why) {
    Figure f;
    f.error = std::move(why);
    return f;
}

Path& Path::put(char c, std::initializer_list<Pt> ps) {
    d_ += c;
    for (const Pt& p : ps) {
        if (d_.back() != c) d_ += ' ';
        d_ += num(p.x) + ' ' + num(p.y);
    }
    return *this;
}

Path& Path::arc(double rx, double ry, bool large, bool sweep, Pt p) {
    d_ += 'A' + num(rx) + ' ' + num(ry) + " 0 " + (large ? "1 " : "0 ") + (sweep ? "1 " : "0 ") + num(p.x) + ' ' + num(p.y);
    return *this;
}

Canvas::Canvas(const FigureStyle& s) : st(s) {
    edge_ink = mix(s.line, s.dim, 0.55);
    group_fill = mix(s.ground, s.accent, 0.055);
    group_line = mix(s.ground, s.line, 0.6);
}

void Canvas::grow(const Box& b) noexcept {
    if (!any_) ink_ = b, any_ = true;
    else ink_.take(b);
}

void Canvas::put(const Paint& p) {
    std::string s = " fill=\"" + escape(p.fill) + '"';
    if (p.stroke != "none" && p.width > 0) {
        s += " stroke=\"" + escape(p.stroke) + "\" stroke-width=\"" + num(p.width) + "\" stroke-linejoin=\"round\" stroke-linecap=\"" + (p.dash.empty() ? "round" : "butt") + '"';
        if (!p.dash.empty()) s += " stroke-dasharray=\"" + escape(p.dash) + '"';
    }
    if (p.opacity < 1) s += " opacity=\"" + num(p.opacity) + '"';
    put(s + "/>\n");
}

void Canvas::rect(const Box& b, double r, const Paint& p) {
    put("<rect x=\"" + num(b.x) + "\" y=\"" + num(b.y) + "\" width=\"" + num(std::max(0.0, b.w)) + "\" height=\"" + num(std::max(0.0, b.h)) + '"');
    if (r > 0) put(" rx=\"" + num(std::min({r, b.w / 2, b.h / 2})) + '"');
    put(p);
    grow(b.grown(p.stroke == "none" ? 0 : p.width / 2));
}

void Canvas::path(const std::string& d, const Paint& p, const Box& bounds) {
    put("<path d=\"" + d + '"');
    put(p);
    grow(bounds.grown(p.stroke == "none" ? 0 : p.width / 2));
}

void Canvas::poly(const std::vector<Pt>& pts, const Paint& p, bool closed) {
    if (pts.empty()) return;
    Path d;
    Box b{pts[0].x, pts[0].y, 0, 0};
    d.move(pts[0]);
    for (std::size_t i = 1; i < pts.size(); ++i) d.to(pts[i]), b.take({pts[i].x, pts[i].y, 0, 0});
    if (closed) d.close();
    path(d.d(), p, b);
}

void Canvas::circle(Pt c, double r, const Paint& p) {
    put("<circle cx=\"" + num(c.x) + "\" cy=\"" + num(c.y) + "\" r=\"" + num(r) + '"');
    put(p);
    grow(round_pt(c, 2 * r, 2 * r).grown(p.stroke == "none" ? 0 : p.width / 2));
}

void Canvas::line(Pt a, Pt b, const Paint& p) { poly({a, b}, p, false); }

void Canvas::text(Pt at, std::string_view s, const Ink& ink) {
    if (trim(s).empty()) return;
    const double w = text_width(st, s, ink.px, ink.bold) * (ink.mono && !st.measure ? 1.15 : 1);
    std::string t = "<text x=\"" + num(at.x) + "\" y=\"" + num(at.y + ink.px * 0.35) + "\" font-family=\"" + escape(ink.mono ? st.mono : st.font) + "\" font-size=\"" + num(ink.px) + "\" fill=\"" + escape(ink.colour) + '"';
    if (ink.anchor != Anchor::start) t += ink.anchor == Anchor::middle ? " text-anchor=\"middle\"" : " text-anchor=\"end\"";
    if (ink.bold) t += " font-weight=\"600\"";
    if (ink.italic) t += " font-style=\"italic\"";
    put(t + '>' + escape(s) + "</text>\n");
    const double x = ink.anchor == Anchor::start ? at.x : ink.anchor == Anchor::middle ? at.x - w / 2 : at.x - w;
    grow({x, at.y - ink.px * 0.7, w, ink.px * 1.4});
}

void Canvas::text(Pt centre, const Label& l, const std::string& colour, Anchor a, bool bold, bool italic) {
    const double lh = l.px * 1.4;
    double y = centre.y - (len(l.lines) - 1) * lh / 2;
    for (const auto& runs : l.lines) {
        if (runs.size() == 1) {
            text({centre.x, y}, runs[0].text, {colour, l.px, bold || runs[0].bold, italic || runs[0].italic, false, a});
        } else if (!runs.empty()) {
            // runs of different looks: each placed by its measured width, so that no renderer's idea of the space between them matters
            double w = 0;
            for (const auto& r : runs) w += text_width(st, r.text, l.px, bold || r.bold);
            double x = a == Anchor::start ? centre.x : a == Anchor::middle ? centre.x - w / 2 : centre.x - w;
            for (const auto& r : runs) {
                const auto lead = r.text.size() - std::string_view(r.text).substr(std::min(r.text.find_first_not_of(' '), r.text.size())).size();
                const double skip = text_width(st, std::string_view(r.text).substr(0, lead), l.px, bold || r.bold);
                text({x + skip, y}, std::string_view(r.text).substr(lead), {colour, l.px, bold || r.bold, italic || r.italic, false, Anchor::start});
                x += text_width(st, r.text, l.px, bold || r.bold);
            }
        }
        y += lh;
    }
}

void Canvas::tag(Pt centre, const Label& l, const std::string& colour) {
    if (l.empty()) return;
    const Box b = round_pt(centre, l.w + 8, l.h + 2);
    std::string under = st.ground;
    for (const auto& [g, fill] : grounds)   // the innermost comes last
        if (b.x > g.x && b.y > g.y && b.right() < g.right() && b.bottom() < g.bottom()) under = fill;
    std::string ink = colour.empty() ? mix(st.dim, st.ink, 0.4) : colour;
    if (under != st.ground && contrast(ink, under) < 3) ink = ink_on(under, st);
    rect(b, 4, {.fill = under, .opacity = 0.92});
    text(centre, l, ink);
}

namespace {

/// How much of the line a mark covers.
[[nodiscard]] double covers(Mark m) noexcept {
    switch (m) {
        case Mark::arrow: return 7;
        case Mark::circle: return 8;
        case Mark::triangle: return 11;
        case Mark::diamond:
        case Mark::diamond_full: return 15;
        case Mark::lollipop: return 11;
        default: return 0;
    }
}

} // namespace

void Canvas::mark(Mark m, Pt tip, Pt dir, const std::string& colour, double width) {
    const double n = std::hypot(dir.x, dir.y);
    if (m == Mark::none || n < 1e-9) return;
    const Pt u{dir.x / n, dir.y / n}, v{-u.y, u.x};
    // `back` along the line from the tip, `side` across it
    const auto at = [&](double back, double side) { return Pt{tip.x - u.x * back + v.x * side, tip.y - u.y * back + v.y * side}; };
    const double big = std::clamp(width / 1.4, 1.0, 1.7);
    const Paint solid{.fill = colour, .stroke = colour, .width = 1};
    const Paint hollow{.fill = st.ground, .stroke = colour, .width = std::max(1.2, width)};
    const Paint thin{.stroke = colour, .width = std::max(1.3, width)};
    switch (m) {
        case Mark::arrow: poly({at(0.6, 0), at(8.6 * big, 3.9 * big), at(7 * big, 0), at(8.6 * big, -3.9 * big)}, solid); break;
        case Mark::open: poly({at(7.5, 4), at(0.6, 0), at(7.5, -4)}, thin, false); break;
        case Mark::half_top: poly({at(0.6, 0), at(8, 4.2), at(7, 0)}, solid); break;
        case Mark::half_bottom: poly({at(0.6, 0), at(8, -4.2), at(7, 0)}, solid); break;
        case Mark::circle: circle(at(4.4, 0), 3.7, solid); break;
        case Mark::cross:
            line(at(2, 4), at(10, -4), {.stroke = colour, .width = std::max(1.6, width)});
            line(at(2, -4), at(10, 4), {.stroke = colour, .width = std::max(1.6, width)});
            break;
        case Mark::triangle: poly({at(0.6, 0), at(12, 6.5), at(12, -6.5)}, hollow); break;
        case Mark::diamond: poly({at(0.6, 0), at(8, 4.6), at(15.4, 0), at(8, -4.6)}, hollow); break;
        case Mark::diamond_full: poly({at(0.6, 0), at(8, 4.6), at(15.4, 0), at(8, -4.6)}, solid); break;
        case Mark::lollipop: circle(at(5.6, 0), 5, hollow); break;
        case Mark::one: line(at(6, 5), at(6, -5), thin), line(at(10, 5), at(10, -5), thin); break;
        case Mark::zero_one: line(at(6, 5), at(6, -5), thin), circle(at(12.5, 0), 3.4, hollow); break;
        case Mark::one_many:
        case Mark::zero_many:
            poly({at(0, 5.5), at(9, 0), at(0, -5.5)}, thin, false);
            if (m == Mark::one_many) line(at(12.5, 5), at(12.5, -5), thin);
            else circle(at(12.6, 0), 3.4, hollow);
            break;
        case Mark::none: break;
    }
}

void Canvas::edge(std::vector<Pt> c, const Stroke& s) {
    if (c.size() < 4 || (c.size() - 1) % 3 != 0) return;
    const std::size_t e = c.size() - 1;
    const auto away = [](Pt from, Pt a, Pt b, Pt d) {   // the direction into `from`, whatever control points fall on it
        for (const Pt& p : {a, b, d})
            if (std::hypot(from.x - p.x, from.y - p.y) > 0.01) return Pt{from.x - p.x, from.y - p.y};
        return Pt{0, 1};
    };
    const Pt din = away(c[0], c[1], c[2], c[3]), dout = away(c[e], c[e - 1], c[e - 2], c[e - 3]);
    const Pt tip0 = c[0], tip1 = c[e];
    const double big = std::clamp(s.width / 1.4, 1.0, 1.7);
    const auto pull = [&](std::size_t i, std::size_t ctl, Pt dir, Mark m) {
        const double n = std::hypot(dir.x, dir.y), by = covers(m) * (m == Mark::arrow ? big : 1);
        const Pt d{dir.x / n * by, dir.y / n * by};
        c[i] = {c[i].x - d.x, c[i].y - d.y};
        c[ctl] = {c[ctl].x - d.x, c[ctl].y - d.y};
    };
    pull(0, 1, din, s.from);
    pull(e, e - 1, dout, s.to);
    Path d;
    d.move(c[0]);
    Box b{c[0].x, c[0].y, 0, 0};
    for (std::size_t i = 1; i + 2 < c.size() + 0; i += 3) {
        const auto flat = [&](Pt p, Pt q, Pt r) { return std::abs((q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x)) < 0.01; };
        if (flat(c[i - 1], c[i + 2], c[i]) && flat(c[i - 1], c[i + 2], c[i + 1])) d.to(c[i + 2]);
        else d.curve(c[i], c[i + 1], c[i + 2]);
        for (std::size_t k = i; k < i + 3; ++k) b.take({c[k].x, c[k].y, 0, 0});
    }
    path(d.d(), {.stroke = s.colour, .width = s.width, .dash = s.dash}, b);
    mark(s.from, tip0, din, s.colour, s.width);
    mark(s.to, tip1, dout, s.colour, s.width);
}

Figure Canvas::finish(std::string_view title, double margin) {
    if (!any_) return failed("There is nothing in this diagram yet");
    if (const std::string t = plain(title); !t.empty()) {
        const double px = st.px * 1.2;
        const std::string shown = fitted(st, t, px, std::max(ink_.w, 480.0), true);
        on(over).text({ink_.cx(), ink_.y - px * 1.3}, shown, {st.ink, px, true});
    }
    Figure f;
    const Box b = ink_.grown(margin);
    // whole pixels: a picture's edge between two is a blurred one
    const double x = std::floor(b.x), y = std::floor(b.y), w = std::ceil(b.right()) - x, h = std::ceil(b.bottom()) - y;
    f.w = static_cast<float>(w), f.h = static_cast<float>(h);
    f.svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + num(w) + "\" height=\"" + num(h) + "\" viewBox=\"" + num(x) + ' ' + num(y) + ' ' + num(w) + ' ' + num(h) + "\">\n";
    for (const auto& l : layers_) f.svg += l;
    f.svg += "</svg>\n";
    return f;
}

// ── which kind ──────────────────────────────────────────────────────────────

Source read_source(std::string_view text) {
    Source out;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    int no = 0;
    bool front = false, first = true, directive = false;
    for (std::size_t i = 0; i <= text.size();) {
        const auto e = std::min(text.find('\n', i), text.size());
        const auto raw = text.substr(i, e - i);
        i = e + 1;
        ++no;
        const auto line = trim(raw);
        if (line.empty()) continue;
        if (first && line == "---") { front = true; first = false; continue; }
        first = false;
        if (front) {
            if (line == "---") front = false;
            else if (line.starts_with("title:")) out.title = unquote(line.substr(6));
            continue;
        }
        if (directive || line.starts_with("%%{")) {   // %%{init: ...}%%, over as many lines as it likes
            directive = line.find("}%%") == std::string_view::npos;
            continue;
        }
        if (line.starts_with("%%")) continue;
        if (out.kind.empty()) {
            const auto n = std::min(line.find_first_of(" \t;:"), line.size());
            out.kind = std::string(line.substr(0, n));
            auto rest = trim(line.substr(n));
            while (rest.starts_with(':')) rest = trim(rest.substr(1));
            out.head = std::string(rest);
            continue;
        }
        int indent = 0;
        for (const char c : raw) {
            if (c == ' ') ++indent;
            else if (c == '\t') indent += 4;
            else break;
        }
        out.lines.push_back({std::string(line), no, indent});
    }
    return out;
}

namespace {

/// A kind that can also only tell what it read, asked to draw.
template <auto F> Figure drawn(const Source& s, const FigureStyle& st) { return F(s, st, nullptr); }

[[nodiscard]] Figure draw(std::string_view text, const FigureStyle& st) {
    if (text.size() > 400'000) return failed("This diagram is too large to draw");
    const Source s = read_source(text);
    if (s.kind.empty()) return failed("There is no diagram here yet");
    using Draw = Figure (*)(const Source&, const FigureStyle&);
    constexpr std::array<std::pair<std::string_view, Draw>, 25> kKinds{{
        {"flowchart", drawn<draw_flow>}, {"flowchart-elk", drawn<draw_flow>}, {"graph", drawn<draw_flow>}, {"sequenceDiagram", drawn<draw_sequence>},
        {"stateDiagram", drawn<draw_state>}, {"stateDiagram-v2", drawn<draw_state>}, {"classDiagram", drawn<draw_class>}, {"classDiagram-v2", drawn<draw_class>},
        {"erDiagram", drawn<draw_er>}, {"pie", drawn<draw_pie>}, {"gantt", drawn<draw_gantt>}, {"mindmap", drawn<draw_mindmap>}, {"timeline", draw_timeline},
        {"gitGraph", draw_git}, {"quadrantChart", draw_quadrant}, {"xychart-beta", draw_xychart}, {"xychart", draw_xychart},
        {"journey", draw_journey}, {"packet-beta", draw_packet}, {"packet", draw_packet}, {"kanban", draw_kanban},
        {"Flowchart", drawn<draw_flow>}, {"Graph", drawn<draw_flow>}, {"SequenceDiagram", drawn<draw_sequence>}, {"gitgraph", draw_git}}};
    for (const auto& [name, f] : kKinds)
        if (name == s.kind) {
            // more pixels than any screen shows: a slip in the text (a date in the year 20000), not a drawing
            Figure fig = f(s, st);
            if (fig.ok() && (fig.w > 60'000 || fig.h > 60'000)) return failed("This diagram is too large to draw");
            return fig;
        }
    std::string kind;
    for (std::size_t i = 0; i < s.kind.size() && i < 40;) add_utf8(kind, next_char(s.kind, i));
    return failed("This kind of diagram (" + kind + ") can't be drawn yet");
}

} // namespace
} // namespace diagram

Figure diagram_figure(std::string_view source, const FigureStyle& style) {
    try {
        return diagram::draw(source, style);
    } catch (...) {   // out of memory, or a `measure` that throws: the text is shown instead
        Figure f;
        f.error = "This diagram can't be drawn";
        return f;
    }
}

} // namespace eemacs::core
