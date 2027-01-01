#pragma once
// eemacs::office — what Word's files and PowerPoint's have in common: parts, and which part "rId5" is.

#include "xml.hpp"
#include "zip.hpp"

#include <map>
#include <string>

namespace eemacs::office {

struct Relation { std::string type, target; bool outside = false; };   // `target`: a part of the archive, or an address outside
/// The relations of `part` ("word/document.xml"), by their names.
[[nodiscard]] std::map<std::string, Relation> relations(const Zip& z, std::string_view part);
/// The part the whole file begins at ("word/document.xml").
[[nodiscard]] std::string main_part(const Zip& z, std::string_view otherwise);
/// Of `in`, the first of that type ("styles"), "" without one.
[[nodiscard]] std::string related(const std::map<std::string, Relation>& in, std::string_view type);
/// `n` of a list numbered as `format` says: decimal, lowerLetter, upperRoman...
[[nodiscard]] std::string numeral(long n, std::string_view format);
/// A letter of the Symbol or Wingdings font as the sign it draws.
[[nodiscard]] std::string symbol(char32_t c, std::string_view font);
/// Is it a font whose letters are all as wide as each other, for code?
[[nodiscard]] bool typewriter(std::string_view font);

} // namespace eemacs::office
