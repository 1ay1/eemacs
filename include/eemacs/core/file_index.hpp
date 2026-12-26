#pragma once
// eemacs::core — every file of a project, ready for Quick Open: ranked by
// core::fuzzy's score at each letter typed, in a millisecond or so for a
// hundred thousand files (one block of text, a letter mask to skip most of
// them, a few threads for the rest).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

class FileIndex {
  public:
    struct Hit {
        std::string_view path;
        std::vector<int> matches;   // indices of the letters that matched, in `path`
    };
    struct Hits {
        std::size_t      total = 0;
        std::vector<Hit> best;   // best first, at most `limit`
    };

    FileIndex() = default;
    /// `list`: paths from the project's root, each ending in `end`.
    explicit FileIndex(std::string list, char end = '\0');

    [[nodiscard]] std::size_t size() const noexcept { return files_.size(); }
    /// An empty query gives the files in their own order.
    [[nodiscard]] Hits rank(std::string_view query, std::size_t limit) const;

  private:
    struct File { std::uint32_t at, size, name; std::uint64_t letters; };   // name: where the file's name starts in its path
    std::string       text_;
    std::vector<File> files_;
};

} // namespace eemacs::core
