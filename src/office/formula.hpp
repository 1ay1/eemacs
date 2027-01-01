#pragma once
// eemacs::office — the formulas of Word and of the web, as the TeX the document view draws.

#include "xml.hpp"

#include <string>

namespace eemacs::office {

[[nodiscard]] std::string omml(const xml::Node& n);     // Word's <m:oMath>
[[nodiscard]] std::string mathml(const xml::Node& n);   // <math>, of EPUB, HTML and ODF

} // namespace eemacs::office
