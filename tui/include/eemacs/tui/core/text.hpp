#pragma once
// eemacs::tui — Text: an immutable, fontified snapshot of a buffer.
//
// The UI never sees a live buffer. It sees a `std::shared_ptr<const Text>`:
// lines plus per-line font-lock spans, frozen at the moment the snapshot
// was taken. Sharing is cheap, the render thread can't race the editor,
// and a widget holding one is still a plain value.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../face/face.hpp"
#include "geometry.hpp"

namespace eemacs::tui {

enum class Lang : std::uint8_t { plain, cpp, c, elisp, python, rust, shell, json, cmake, markdown };

/// A face over bytes [beg, beg+len) of ONE line.
struct FaceSpan {
    std::uint32_t beg = 0;
    std::uint32_t len = 0;
    Face          face = Face::default_;
};

struct Text {
    std::vector<std::string>           lines;
    std::vector<std::vector<FaceSpan>> faces;   // parallel to lines; sorted, non-overlapping
    Lang                               lang = Lang::plain;

    [[nodiscard]] int line_count() const noexcept { return static_cast<int>(lines.size()); }
    [[nodiscard]] std::string_view line(int i) const noexcept {
        return i >= 0 && i < line_count() ? std::string_view(lines[static_cast<std::size_t>(i)])
                                          : std::string_view{};
    }

    /// Split + fontify. Uses maya's lexers for C-family/Python/Rust/shell/
    /// JSON and eemacs's own for Emacs Lisp.
    [[nodiscard]] static std::shared_ptr<const Text> make(std::string_view src, Lang lang);
};

// ── code-point / column helpers ──────────────────────────────────────────

/// Byte offset of code point `col` in `line` (clamped to the line's end).
[[nodiscard]] std::size_t byte_of_col(std::string_view line, int col) noexcept;
/// Number of code points in `line`.
[[nodiscard]] int col_count(std::string_view line) noexcept;
/// Display width of the first `col` code points.
[[nodiscard]] int display_width_to(std::string_view line, int col) noexcept;
/// The code point under display column `x` when the line is shown from
/// code point `first`.
[[nodiscard]] int col_at_display(std::string_view line, int first, int x) noexcept;

/// Word boundaries around `p` (for double-click selection).
[[nodiscard]] Range word_at(const Text& t, Pos p) noexcept;

} // namespace eemacs::tui
