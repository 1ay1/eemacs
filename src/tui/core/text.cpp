// eemacs::tui — Text: the face of each syntax class, and column math.

#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/core/runs.hpp>

#include <algorithm>
#include <cctype>

#include <maya/element/text.hpp>
#include <maya/text/unicode_width.hpp>

namespace eemacs::tui {

Face face_of(Syn s) noexcept {
    switch (s) {
    case Syn::keyword:  return Face::font_lock_keyword;
    case Syn::type:     return Face::font_lock_type;
    case Syn::function: return Face::font_lock_function;
    case Syn::number:   return Face::font_lock_number;
    case Syn::string:   return Face::font_lock_string;
    case Syn::comment:  return Face::font_lock_comment;
    case Syn::constant: return Face::font_lock_constant;
    case Syn::op:       return Face::font_lock_operator;
    case Syn::punct:    return Face::font_lock_punctuation;
    case Syn::preproc:  return Face::font_lock_preprocessor;
    case Syn::property: return Face::font_lock_property;
    case Syn::builtin:  return Face::font_lock_attribute;
    case Syn::heading:  return Face::font_lock_keyword;
    case Syn::text:     break;
    }
    return Face::default_;
}

std::shared_ptr<const Text> Text::make(std::string_view src, Lang lang) {
    return of(eemacs::core::Document::from(src, lang));
}

std::shared_ptr<const Text> Text::of(eemacs::core::Document d) {
    return std::make_shared<const Text>(Text{.doc = std::move(d), .faces = {}});
}

// ── column math ───────────────────────────────────────────────────────────

std::size_t byte_of_col(std::string_view line, int col) noexcept {
    std::size_t pos = 0;
    for (int c = 0; c < col && pos < line.size(); ++c) (void)maya::decode_utf8(line, pos);
    return pos;
}

int col_count(std::string_view line) noexcept {
    int n = 0;
    for (std::size_t pos = 0; pos < line.size(); ++n) (void)maya::decode_utf8(line, pos);
    return n;
}

int cells_at(char32_t cp, int x) noexcept {
    constexpr int kTab = 4;
    return cp == U'\t' ? kTab - x % kTab : std::max(0, maya::unicode::char_width(cp));
}

int display_width_to(std::string_view line, int col) noexcept {
    int w = 0;
    std::size_t pos = 0;
    for (int c = 0; c < col && pos < line.size(); ++c)
        w += cells_at(maya::decode_utf8(line, pos), w);
    return w;
}

int col_at_display(std::string_view line, int first, int x) noexcept {
    std::size_t pos = byte_of_col(line, first);
    const int left = display_width_to(line, first);
    int col = first, w = 0;
    while (pos < line.size()) {
        const int cw = std::max(1, cells_at(maya::decode_utf8(line, pos), left + w));
        if (w + cw > x) return col;
        w += cw;
        ++col;
    }
    return col + std::max(0, x - w);   // past EOL: virtual column (clamped by the caller)
}

Range word_at(const Text& t, Pos p) noexcept {
    const std::string_view s = t.line(p.line);
    auto is_word = [](unsigned char c) { return std::isalnum(c) || c == '_' || c >= 0x80; };
    std::size_t b = byte_of_col(s, p.col);
    if (b >= s.size() || !is_word(static_cast<unsigned char>(s[b]))) return {p, {p.line, p.col + 1}};
    std::size_t a = b, e = b;
    while (a > 0 && is_word(static_cast<unsigned char>(s[a - 1]))) --a;
    while (e < s.size() && is_word(static_cast<unsigned char>(s[e]))) ++e;
    return {{p.line, col_count(s.substr(0, a))}, {p.line, col_count(s.substr(0, e))}};
}

std::string ellipsize(std::string_view s, int cols) {
    if (cols <= 0) return {};
    if (maya::string_width(s) <= cols) return std::string(s);
    std::string out;
    int w = 0;
    std::size_t pos = 0;
    while (pos < s.size()) {
        const std::size_t start = pos;
        const int cw = std::max(0, maya::unicode::char_width(maya::decode_utf8(s, pos)));
        if (w + cw > cols - 1) break;
        out.append(s.substr(start, pos - start));
        w += cw;
    }
    out += "\u2026";
    return out;
}

} // namespace eemacs::tui
