// eemacs::tui — Text snapshot: splitting, fontification, column math.

#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/core/runs.hpp>

#include <algorithm>
#include <array>
#include <cctype>

#include <maya/element/text.hpp>
#include <maya/text/unicode_width.hpp>
#include <maya/widget/agentty/markdown/highlight.hpp>

namespace eemacs::tui {

namespace {

[[nodiscard]] Face face_of(maya::syntax::Capture c) noexcept {
    using C = maya::syntax::Capture;
    switch (c) {
        case C::Keyword:     return Face::font_lock_keyword;
        case C::KeywordCtrl: return Face::font_lock_control;
        case C::Type:        return Face::font_lock_type;
        case C::Function:    return Face::font_lock_function;
        case C::String:      return Face::font_lock_string;
        case C::Number:      return Face::font_lock_number;
        case C::Comment:     return Face::font_lock_comment;
        case C::Constant:    return Face::font_lock_constant;
        case C::Operator:    return Face::font_lock_operator;
        case C::Punctuation: return Face::font_lock_punctuation;
        case C::Preproc:     return Face::font_lock_preprocessor;
        case C::Attribute:   return Face::font_lock_attribute;
        case C::Variable:    return Face::font_lock_variable;
        case C::Property:    return Face::font_lock_property;
        default:             return Face::default_;
    }
}

[[nodiscard]] std::optional<maya::syntax::Lang> maya_lang(Lang l) noexcept {
    using M = maya::syntax::Lang;
    switch (l) {
        case Lang::cpp:    return M::Cpp;
        case Lang::c:      return M::C;
        case Lang::python: return M::Python;
        case Lang::rust:   return M::Rust;
        case Lang::shell:  return M::Shell;
        case Lang::cmake:  return M::Shell;
        case Lang::json:   return M::Json;
        default:           return std::nullopt;
    }
}

struct LineIndex {
    std::vector<std::size_t> starts;   // byte offset of each line in src
};

/// Distribute whole-source spans onto lines (a block comment spans many).
void distribute(std::string_view src, const LineIndex& idx, std::uint32_t beg, std::uint32_t len,
                Face face, std::vector<std::vector<FaceSpan>>& out) {
    if (face == Face::default_ || len == 0) return;
    const std::size_t end = std::size_t{beg} + len;
    auto it = std::upper_bound(idx.starts.begin(), idx.starts.end(), std::size_t{beg});
    std::size_t li = static_cast<std::size_t>(it - idx.starts.begin()) - 1;
    for (; li < idx.starts.size(); ++li) {
        const std::size_t ls = idx.starts[li];
        const std::size_t le = li + 1 < idx.starts.size() ? idx.starts[li + 1] - 1 : src.size();
        if (ls >= end) break;
        const std::size_t a = std::max(ls, std::size_t{beg});
        const std::size_t b = std::min(le, end);
        if (b > a)
            out[li].push_back({static_cast<std::uint32_t>(a - ls),
                               static_cast<std::uint32_t>(b - a), face});
    }
}

// ── a small Emacs Lisp fontifier ─────────────────────────────────────────

constexpr auto kLispKeywords = std::to_array<std::string_view>({
    "defun", "defmacro", "defvar", "defcustom", "defconst", "defface",
    "let", "let*", "if", "when", "unless", "cond", "progn", "lambda", "setq", "setq-local",
    "require", "provide", "use-package", "with-eval-after-load", "dolist", "while",
    "and", "or", "not", "interactive", "save-excursion", "pcase", "cl-defun", "add-hook",
    "define-key", "keymap-set", "global-set-key",
});
constexpr auto kLispDefiners = std::to_array<std::string_view>({
    "defun", "defmacro", "cl-defun", "defvar", "defcustom", "defconst", "defface",
});

void fontify_lisp(const std::vector<std::string>& lines, std::vector<std::vector<FaceSpan>>& out) {
    auto is_sym = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || std::string_view("-+*/_<>=!?:&%.").find(c) != std::string_view::npos;
    };
    for (std::size_t li = 0; li < lines.size(); ++li) {
        const std::string& s = lines[li];
        auto& spans = out[li];
        std::string_view prev_sym;
        bool after_paren = false;
        for (std::size_t i = 0; i < s.size();) {
            const char c = s[i];
            const auto put = [&](std::size_t a, std::size_t b, Face f) {
                spans.push_back({static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b - a), f});
            };
            if (c == ';') { put(i, s.size(), Face::font_lock_comment); break; }
            if (c == '"') {
                std::size_t j = i + 1;
                while (j < s.size() && s[j] != '"') j += (s[j] == '\\') ? 2 : 1;
                j = std::min(j + 1, s.size());
                put(i, j, Face::font_lock_string);
                i = j; after_paren = false; continue;
            }
            if (c == '(' || c == ')' || c == '\'' || c == '`' || c == ',') {
                put(i, i + 1, Face::font_lock_punctuation);
                after_paren = c == '(';
                ++i; continue;
            }
            if (is_sym(c)) {
                std::size_t j = i;
                while (j < s.size() && is_sym(s[j])) ++j;
                const std::string_view sym(s.data() + i, j - i);
                Face f = Face::default_;
                if (sym.front() == ':') f = Face::font_lock_constant;
                else if (sym == "t" || sym == "nil") f = Face::font_lock_constant;
                else if (std::isdigit(static_cast<unsigned char>(sym.front()))) f = Face::font_lock_number;
                else if (after_paren && std::ranges::contains(kLispKeywords, sym)) f = Face::font_lock_keyword;
                else if (std::ranges::contains(kLispDefiners, prev_sym)) f = Face::font_lock_function;
                else if (after_paren) f = Face::font_lock_function;
                if (f != Face::default_) put(i, j, f);
                prev_sym = sym;
                after_paren = false;
                i = j; continue;
            }
            ++i;
        }
    }
}

} // namespace

std::shared_ptr<const Text> Text::make(std::string_view src, Lang lang) {
    auto t = std::make_shared<Text>();
    t->lang = lang;
    LineIndex idx;
    std::size_t at = 0;
    while (true) {
        idx.starts.push_back(at);
        const std::size_t nl = src.find('\n', at);
        t->lines.emplace_back(src.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at));
        if (nl == std::string_view::npos) break;
        at = nl + 1;
    }
    t->faces.resize(t->lines.size());

    if (lang == Lang::elisp) {
        fontify_lisp(t->lines, t->faces);
    } else if (const auto ml = maya_lang(lang)) {
        for (const auto& sp : maya::syntax::highlight(src, *ml))
            distribute(src, idx, sp.start, sp.len, face_of(sp.cap), t->faces);
    }
    for (auto& v : t->faces)
        std::ranges::sort(v, {}, &FaceSpan::beg);
    return t;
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

int display_width_to(std::string_view line, int col) noexcept {
    int w = 0;
    std::size_t pos = 0;
    for (int c = 0; c < col && pos < line.size(); ++c)
        w += std::max(0, maya::unicode::char_width(maya::decode_utf8(line, pos)));
    return w;
}

int col_at_display(std::string_view line, int first, int x) noexcept {
    std::size_t pos = byte_of_col(line, first);
    int col = first, w = 0;
    while (pos < line.size()) {
        const int cw = std::max(1, maya::unicode::char_width(maya::decode_utf8(line, pos)));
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
