#pragma once
// eemacs::core — version-control changes in a buffer, as the gutter shows
// them (diff-hl): lines added, modified or removed since the last commit,
// grouped into hunks. Both frontends step through hunks (C-x v ] / [) and
// summarise them (C-x v =) from their gutter marks.

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

enum class ChangeKind : unsigned char { added, modified, removed };

struct ChangedLine {
    int        line = 0;
    ChangeKind kind = ChangeKind::modified;
    friend constexpr bool operator==(const ChangedLine&, const ChangedLine&) = default;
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

/// What a changed line used to be, for the preview's sample buffer (a real
/// build asks git). A modified line's old text; at a removal mark, the lines
/// that were removed there. Lines are 0-based buffer lines.
struct LineHistory {
    int                                line = 0;
    std::vector<std::string_view>      was;
};
[[nodiscard]] std::span<const LineHistory> sample_history(bool gui) noexcept;

/// The hover card for a gutter change mark: a title, the body ("Was:" and
/// the old lines, or what kind of change it is), a quiet footer.
struct ChangeCard {
    std::string              title;
    std::vector<std::string> body;
    std::string              footer;
};
[[nodiscard]] ChangeCard change_card(ChangeKind kind, std::span<const std::string_view> was, bool beginner);

/// Revert a hunk (diff-hl-revert-hunk): the lines to put back, as
/// {line, old text}. Only for a modified hunk whose every line has exactly
/// one old line — reverting it changes no line numbers. Added and removed
/// hunks shift the rest of the buffer and need the editing core: nullopt.
struct LineRevert {
    int              line = 0;
    std::string_view was;
};
[[nodiscard]] std::optional<std::vector<LineRevert>> revert_plan(const Hunk& h, std::span<const LineHistory> history);
/// "Put back 2 lines" / "Reverted hunk (2 lines)".
[[nodiscard]] std::string revert_message(int lines, bool beginner);
/// Why a hunk can't be reverted in the preview, or that there's none at point.
[[nodiscard]] std::string revert_refusal(std::optional<ChangeKind> kind, bool beginner);

/// Right-click on a change mark: a header, then what you can do with the hunk.
/// `revertible`: revert_plan has a plan for it. `staged_ok`: the hunk can be
/// staged (a real git repository, not the preview).
enum class ChangeAction : unsigned char { revert, next, previous, summary, stage };
struct ChangeMenuRow {
    enum class Kind : unsigned char { header, item, separator };
    Kind                        kind = Kind::item;
    std::string                 label;
    std::string                 keys;      // Emacs Mode only
    std::optional<ChangeAction> action;
    bool                        enabled = true;
};
[[nodiscard]] std::vector<ChangeMenuRow> change_menu(ChangeKind kind, bool revertible, bool beginner, bool staged_ok = false);

} // namespace eemacs::core
