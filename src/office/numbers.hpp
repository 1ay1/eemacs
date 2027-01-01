#pragma once
// eemacs::office — a workbook's numbers as they are seen: 45352 is "2024-03-01"
// where its cell's format says so.

#include <string>
#include <string_view>

namespace eemacs::office {

/// `v` as Excel shows it in a cell with that format ("0.00%", "yyyy-mm-dd").
[[nodiscard]] std::string number_shown(double v, std::string_view format, bool from_1904 = false);
/// Words in a cell with that format ("@ kg").
[[nodiscard]] std::string words_shown(std::string_view words, std::string_view format);
/// The formats that have numbers instead of being written down in the file.
[[nodiscard]] std::string_view built_in_format(int id);

} // namespace eemacs::office
