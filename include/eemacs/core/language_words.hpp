#pragma once
// The words a language's own table knows (its keywords, types and constants),
// for the completion popup of a file no language server reads.  A header of
// its own: document.hpp is included by half the program.

#include <string_view>
#include <vector>

namespace eemacs::core {

/// The keywords, types, constants and special names of the language FILE is
/// written in (or of the language called FILE: "kotlin"), when the lexer has
/// a table for that language (C++, Python, Kotlin, SQL...); empty for a
/// language coloured only by its family's rules, whose word list is every
/// family member's.
[[nodiscard]] std::vector<std::string_view> language_words(std::string_view file);

}  // namespace eemacs::core
