#pragma once
// The lexer's table for each language (languages.cpp).  Core's own: the
// table type is mayag's, which nothing outside core sees.

#include <eemacs/core/document.hpp>

#include <mayag/editor/syntax.hpp>

namespace eemacs::core {

/// The words and comment signs of a language; nullptr where there are none
/// (plain text) or the language has a lexer of its own (Emacs Lisp).
[[nodiscard]] const mayag::editor::Language* language_of(Lang l);

}  // namespace eemacs::core
