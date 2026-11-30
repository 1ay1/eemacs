#pragma once
// eemacs::core — hover cards: rest the pointer on a word in code and, after a
// moment, a card explains it. A problem under the pointer wins (flymake's
// message); otherwise the word's documentation (eldoc). Both frontends ask
// here for what a card says and how long to wait; each draws its own card.
//
// The documentation is what the preview "knows" about the symbols in its
// sample C++ buffer; a real build asks the language server and the card is
// the same. The two apps show different sample code, so a symbol can have a
// GUI and a terminal entry.

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

#include <eemacs/core/settings.hpp>

namespace eemacs::core {

/// Long enough not to flicker while the pointer travels across code.
inline constexpr std::chrono::milliseconds kHoverDelay{450};

struct SymbolDoc {
    std::string_view signature;   // "struct TextArea"
    std::string_view body;        // one or two sentences
};

[[nodiscard]] std::optional<SymbolDoc> symbol_doc(std::string_view word, Frontend f) noexcept;

/// The word around code point `col` of `line` as [beg, end) code-point
/// columns, or nullopt when `col` isn't on a word character (identifier
/// characters: letters, digits, '_').
struct WordSpan { int beg = 0, end = 0; };
[[nodiscard]] std::optional<WordSpan> word_at_col(std::string_view line, int col) noexcept;

/// The card's small print: where a problem also shows, or "eldoc" for
/// documentation in Emacs Mode (nothing for beginners).
[[nodiscard]] std::string_view hover_footer(bool problem, bool beginner) noexcept;

} // namespace eemacs::core
