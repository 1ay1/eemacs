#pragma once
// eemacs::office — the numbers of a document's lists, counted as Word counts them.

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>

namespace eemacs::office {

struct Lists {
    struct Level { std::string format = "decimal", text; int start = 1; };   // `text`: "%1.%2)", the levels' numbers in it
    using Levels = std::array<Level, 9>;
    std::map<std::string, Levels> of;           // by a list's name
    std::map<std::string, std::string> shape;   // whose count a list goes on with
    std::map<std::string, std::array<int, 9>> at;
    std::set<std::string> begun;

    /// The next label of a list; nothing when it has none, "" for a bullet.
    [[nodiscard]] std::optional<std::string> next(const std::string& id, int level);
};

} // namespace eemacs::office
