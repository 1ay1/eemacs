#pragma once
// eemacs::gui — Text: an immutable, fontified snapshot of a buffer.
//
// The UI never sees a live buffer. It sees a shared_ptr<const Text>: lines
// plus per-line syntax spans, frozen when taken. Cheap to share, cannot
// race the editor, and a widget holding one is still a plain value.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <mayag/editor/syntax.hpp>
#include <mayag/mayag.hpp>

#include "geometry.hpp"

namespace eemacs::gui {

/// Syntax classes (font-lock faces), each mapped to a face token.
enum class Syn : std::uint8_t {
    text, keyword, type, function, number, string, comment, constant,
    op, punct, preproc, property, builtin, heading,
};
[[nodiscard]] mayag::var::Token token_of(Syn s) noexcept;

/// A syntax class over bytes [beg, beg+len) of ONE line.
struct SynSpan {
    std::uint32_t beg = 0, len = 0;
    Syn           syn = Syn::text;
};

enum class Lang : std::uint8_t { plain, cpp, elisp, python, rust, shell, json, cmake, markdown };

struct Text {
    std::vector<std::string>          lines;
    std::vector<std::vector<SynSpan>> spans;   // parallel to lines; sorted, non-overlapping
    Lang                              lang = Lang::plain;

    [[nodiscard]] int line_count() const noexcept { return static_cast<int>(lines.size()); }
    [[nodiscard]] std::string_view line(int i) const noexcept {
        return i >= 0 && i < line_count() ? std::string_view(lines[static_cast<std::size_t>(i)])
                                          : std::string_view{};
    }

    /// Split + fontify: mayag's lexers for C-family/Python/Rust/shell/JSON/
    /// CMake/Markdown, eemacs's own for Emacs Lisp.
    [[nodiscard]] static std::shared_ptr<const Text> make(std::string_view src, Lang lang);
};

// ── code-point helpers ──────────────────────────────────────────────────
[[nodiscard]] std::size_t byte_of_col(std::string_view line, int col) noexcept;
[[nodiscard]] int col_count(std::string_view line) noexcept;
/// Word around `p` (double-click selection).
[[nodiscard]] Range word_at(const Text& t, Pos p) noexcept;

} // namespace eemacs::gui
