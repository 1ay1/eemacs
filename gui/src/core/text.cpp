// eemacs::gui — Text snapshot: splitting, fontification, column math.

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

namespace {

[[nodiscard]] Syn syn_of(mayag::editor::Tok k) noexcept {
    using T = mayag::editor::Tok;
    switch (k) {
        case T::keyword:  return Syn::keyword;
        case T::type:     return Syn::type;
        case T::function: return Syn::function;
        case T::number:   return Syn::number;
        case T::string:   return Syn::string;
        case T::comment:  return Syn::comment;
        case T::op:       return Syn::op;
        case T::punct:    return Syn::punct;
        case T::constant: return Syn::constant;
        case T::macro:    return Syn::preproc;
        case T::property: return Syn::property;
        case T::special:  return Syn::builtin;
        case T::heading:  return Syn::heading;
        default:          return Syn::text;
    }
}

[[nodiscard]] std::string_view mayag_language(Lang l) noexcept {
    switch (l) {
        case Lang::cpp:      return "C++";
        case Lang::python:   return "Python";
        case Lang::rust:     return "Rust";
        case Lang::shell:    return "Shell";
        case Lang::json:     return "JSON";
        case Lang::cmake:    return "CMake";
        case Lang::markdown: return "Markdown";
        default:             return {};
    }
}

// ── Emacs Lisp ───────────────────────────────────────────────────────────

constexpr auto kLispKeywords = std::to_array<std::string_view>({
    "defun", "defmacro", "defvar", "defcustom", "defconst", "defface", "let", "let*", "if",
    "when", "unless", "cond", "progn", "lambda", "setq", "setq-local", "require", "provide",
    "use-package", "with-eval-after-load", "dolist", "while", "and", "or", "not", "interactive",
    "save-excursion", "pcase", "cl-defun", "add-hook", "keymap-set", "global-set-key",
});
constexpr auto kLispDefiners = std::to_array<std::string_view>({
    "defun", "defmacro", "cl-defun", "defvar", "defcustom", "defconst", "defface",
});

void fontify_lisp(const std::vector<std::string>& lines, std::vector<std::vector<SynSpan>>& out) {
    const auto is_sym = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) ||
               std::string_view("-+*/_<>=!?:&%.").find(c) != std::string_view::npos;
    };
    for (std::size_t li = 0; li < lines.size(); ++li) {
        const std::string& s = lines[li];
        auto& spans = out[li];
        std::string_view prev;
        bool after_paren = false;
        const auto put = [&](std::size_t a, std::size_t b, Syn k) {
            spans.push_back({static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b - a), k});
        };
        for (std::size_t i = 0; i < s.size();) {
            const char c = s[i];
            if (c == ';') { put(i, s.size(), Syn::comment); break; }
            if (c == '"') {
                std::size_t j = i + 1;
                while (j < s.size() && s[j] != '"') j += s[j] == '\\' ? 2 : 1;
                j = std::min(j + 1, s.size());
                put(i, j, Syn::string);
                i = j; after_paren = false; continue;
            }
            if (c == '(' || c == ')' || c == '\'' || c == '`' || c == ',' || c == '#') {
                put(i, i + 1, Syn::punct);
                after_paren = c == '(';
                ++i; continue;
            }
            if (is_sym(c)) {
                std::size_t j = i;
                while (j < s.size() && is_sym(s[j])) ++j;
                const std::string_view sym(s.data() + i, j - i);
                Syn k = Syn::text;
                if (sym.front() == ':' || sym == "t" || sym == "nil") k = Syn::constant;
                else if (std::isdigit(static_cast<unsigned char>(sym.front()))) k = Syn::number;
                else if (after_paren && std::ranges::contains(kLispKeywords, sym)) k = Syn::keyword;
                else if (std::ranges::contains(kLispDefiners, prev)) k = Syn::function;
                else if (after_paren) k = Syn::builtin;
                if (k != Syn::text) put(i, j, k);
                prev = sym;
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
    for (std::size_t at = 0;;) {
        const std::size_t nl = src.find('\n', at);
        t->lines.emplace_back(src.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at));
        if (nl == std::string_view::npos) break;
        at = nl + 1;
    }
    t->spans.resize(t->lines.size());

    if (lang == Lang::elisp) {
        fontify_lisp(t->lines, t->spans);
    } else if (const auto name = mayag_language(lang); !name.empty()) {
        const auto& language = mayag::editor::language_named(name);
        mayag::editor::LineState st{};
        std::vector<mayag::editor::Span> scratch;
        for (std::size_t i = 0; i < t->lines.size(); ++i) {
            scratch.clear();
            st = mayag::editor::highlight_line(language, t->lines[i], st, scratch);
            for (const auto& sp : scratch)
                if (const Syn k = syn_of(sp.kind); k != Syn::text && sp.end > sp.start)
                    t->spans[i].push_back({sp.start, sp.end - sp.start, k});
        }
    }
    for (auto& v : t->spans) std::ranges::sort(v, {}, &SynSpan::beg);
    return t;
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
