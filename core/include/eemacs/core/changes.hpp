#pragma once
// eemacs::core — version-control changes in a buffer, as the gutter shows
// them (diff-hl): lines added, modified or removed since the last commit,
// grouped into hunks. Both frontends step through hunks (C-x v ] / [) and
// summarise them (C-x v =) from their gutter marks.

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace eemacs::core {

enum class ChangeKind : unsigned char { added, modified, removed };

struct ChangedLine {
    int        line = 0;
    ChangeKind kind = ChangeKind::modified;
};

/// A run of consecutive lines with the same kind of change.
struct Hunk {
    int        first = 0, last = 0;   // lines, inclusive
    ChangeKind kind = ChangeKind::modified;
    [[nodiscard]] int lines() const noexcept { return last - first + 1; }
};

/// Hunks in buffer order, from marked lines in any order (duplicates ignored).
[[nodiscard]] std::vector<Hunk> change_hunks(std::span<const ChangedLine> marks);

/// "3 changes: 2 lines added, 2 changed, 1 removed" (beginners) / the same
/// in diff-hl's terms; "No changes since the last commit" when there are none.
[[nodiscard]] std::string change_summary(std::span<const Hunk> hunks, bool beginner);

/// "Change 2 of 3 · 2 lines added" after stepping to hunk `index`.
[[nodiscard]] std::string hunk_message(std::span<const Hunk> hunks, std::size_t index, bool wrapped, bool beginner);

} // namespace eemacs::core
