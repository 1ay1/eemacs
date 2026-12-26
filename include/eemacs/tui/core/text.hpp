#pragma once
// eemacs::tui — Text: an immutable snapshot of a buffer, for drawing.
//
// The UI never sees a live buffer. It sees a shared_ptr<const Text> around a
// core::Document version: lines, per-line syntax runs and per-line stamps,
// frozen when taken. Cheap to share (the document shares structure between
// versions), cannot race the editor, and a widget holding one is a value.
// The lexing is core's, one implementation for both frontends.

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/document.hpp>
#include <eemacs/core/engine_view.hpp>

#include <eemacs/tui/face/face.hpp>
#include <eemacs/tui/core/geometry.hpp>

namespace eemacs::tui {

using Lang = eemacs::core::Lang;
using Syn = eemacs::core::Syntax;
using SynSpan = eemacs::core::SyntaxSpan;

/// The face a syntax class draws in.
[[nodiscard]] Face face_of(Syn s) noexcept;

struct Text {
    eemacs::core::Document doc;
    /// Lisp's realized faces: a syntax span's `face` (> 0) indexes its styles.
    std::shared_ptr<const eemacs::core::FaceSet> faces;

    [[nodiscard]] int line_count() const noexcept { return doc.line_count(); }
    [[nodiscard]] std::string_view line(int i) const noexcept { return doc.line(i); }
    [[nodiscard]] std::span<const SynSpan> syntax(int i) const noexcept { return doc.syntax(i); }
    [[nodiscard]] eemacs::core::LineStamp stamp(int i) const noexcept { return doc.stamp(i); }
    [[nodiscard]] Lang lang() const noexcept { return doc.lang(); }
    /// Every line as strings (core/edit's TextEdit input).
    [[nodiscard]] std::vector<std::string> lines() const { return doc.lines(); }

    /// Split + lex `src`.
    [[nodiscard]] static std::shared_ptr<const Text> make(std::string_view src, Lang lang);
    /// The snapshot of a document version (after an edit).
    [[nodiscard]] static std::shared_ptr<const Text> of(eemacs::core::Document d);
};

// ── code-point / column helpers ──────────────────────────────────────────

/// Byte offset of code point `col` in `line` (clamped to the line's end).
[[nodiscard]] std::size_t byte_of_col(std::string_view line, int col) noexcept;
/// Number of code points in `line`.
[[nodiscard]] int col_count(std::string_view line) noexcept;
/// Display width of the first `col` code points.
[[nodiscard]] int display_width_to(std::string_view line, int col) noexcept;
/// The cells `cp` covers when it starts at cell `x` of its line: a tab
/// reaches to the next stop.
[[nodiscard]] int cells_at(char32_t cp, int x) noexcept;
/// The code point under display column `x` when the line is shown from
/// code point `first`.
[[nodiscard]] int col_at_display(std::string_view line, int first, int x) noexcept;

/// Word boundaries around `p` (for double-click selection).
[[nodiscard]] Range word_at(const Text& t, Pos p) noexcept;

} // namespace eemacs::tui
