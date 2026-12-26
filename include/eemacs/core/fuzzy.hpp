#pragma once
// eemacs::core — fuzzy matching for Quick Open.
//
// The query's characters must appear in order (case-insensitively; spaces
// are ignored), not necessarily together: "tac" finds "text_area.cpp". The
// score favours what people mean: characters at word starts (after / _ - .
// or a camelCase hump), runs of adjacent characters, and matches that start
// early. Every possible starting point of the first character is tried and
// the best alignment wins.

#include <optional>
#include <string_view>
#include <vector>

namespace eemacs::core {

struct FuzzyMatch {
    int              score = 0;
    std::vector<int> matches;   // matched byte indices into the text (ASCII names)
};

[[nodiscard]] std::optional<FuzzyMatch> fuzzy(std::string_view text, std::string_view query);

} // namespace eemacs::core
