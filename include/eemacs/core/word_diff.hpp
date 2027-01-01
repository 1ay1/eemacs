#pragma once
// eemacs::core — which words differ between two pieces of text: what a diff
// marks within its lines.

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace eemacs::core {

struct WordDiff {
    using Ranges = std::vector<std::pair<std::uint32_t, std::uint32_t>>;   // [beg, end) in bytes, in order
    Ranges gone, come;   // of the first text, and of the second
};

/// Nothing is marked when the two have too little in common for marks to say anything, or are very long.
[[nodiscard]] WordDiff word_diff(std::string_view a, std::string_view b);

} // namespace eemacs::core
