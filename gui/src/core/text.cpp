// eemacs::gui — Text: the face token of each syntax class, and column math.

#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>

#include <algorithm>
#include <array>
#include <cctype>

namespace eemacs::gui {

mayag::var::Token token_of(Syn s) noexcept {
    switch (s) {
        case Syn::keyword:  return face::fl_keyword;
        case Syn::type:     return face::fl_type;
        case Syn::function: return face::fl_function;
        case Syn::number:   return face::fl_number;
        case Syn::string:   return face::fl_string;
        case Syn::comment:  return face::fl_comment;
        case Syn::constant: return face::fl_constant;
        case Syn::op:       return face::fl_operator;
        case Syn::punct:    return face::fl_punctuation;
        case Syn::preproc:  return face::fl_preprocessor;
        case Syn::property: return face::fl_property;
        case Syn::builtin:  return face::fl_builtin;
        case Syn::heading:  return face::fl_heading;
        case Syn::text:     break;
    }
    return face::fg_default;
}

std::shared_ptr<const Text> Text::make(std::string_view src, Lang lang) {
    return of(eemacs::core::Document::from(src, lang));
}

std::shared_ptr<const Text> Text::of(eemacs::core::Document d) {
    return std::make_shared<const Text>(Text{std::move(d)});
}
namespace {
[[nodiscard]] std::size_t next_cp(std::string_view s, std::size_t i) noexcept {
    ++i;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return i;
}
} // namespace

std::size_t byte_of_col(std::string_view line, int col) noexcept {
    std::size_t pos = 0;
    for (int c = 0; c < col && pos < line.size(); ++c) pos = next_cp(line, pos);
    return pos;
}

int col_count(std::string_view line) noexcept {
    int n = 0;
    for (std::size_t pos = 0; pos < line.size(); ++n) pos = next_cp(line, pos);
    return n;
}

Range word_at(const Text& t, Pos p) noexcept {
    const std::string_view s = t.line(p.line);
    const auto is_word = [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-' || c >= 0x80; };
    const std::size_t b = byte_of_col(s, p.col);
    if (b >= s.size() || !is_word(static_cast<unsigned char>(s[b]))) return {p, {p.line, p.col + 1}};
    std::size_t a = b, e = b;
    while (a > 0 && is_word(static_cast<unsigned char>(s[a - 1]))) --a;
    while (e < s.size() && is_word(static_cast<unsigned char>(s[e]))) ++e;
    return {{p.line, col_count(s.substr(0, a))}, {p.line, col_count(s.substr(0, e))}};
}

} // namespace eemacs::gui
