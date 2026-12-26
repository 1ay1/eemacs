#pragma once
// eemacs::gui — matched text: a label with some characters emphasised
// (orderless / flex matches in completion lists and corfu).

#include <string_view>
#include <vector>

#include <mayag/mayag.hpp>

namespace eemacs::gui {

/// `s` as runs, the code points listed in `matches` set in `hit` (bold).
[[nodiscard]] mayag::Node matched_text(std::string_view s, const std::vector<int>& matches, float size,
                                       mayag::var::Token base, mayag::var::Token hit, bool mono = false);

} // namespace eemacs::gui
