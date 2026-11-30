#pragma once
// eemacs::core — editing a buffer's lines, for both frontends: replace a
// range with text (typing, Enter, Backspace, Delete and typing over a
// selection are all this), and say how the lines moved so whatever is
// pinned to a line (change marks, problems, breakpoints) can follow.
// Columns are code points, as everywhere in eemacs.

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/changes.hpp>

namespace eemacs::core {

struct TextPos {
    int line = 0, col = 0;
    constexpr auto operator<=>(const TextPos&) const = default;
};

/// What an edit did. Lines before `first` are untouched; `first` itself was
/// rewritten; the next `added` lines are new; everything that was after the
/// replaced range moved by `shift` (added minus the lines joined away).
struct TextEdit {
    std::vector<std::string> lines;
    TextPos                  point;          // after the inserted text
    int                      first = 0;
    int                      added = 0;      // new lines after `first`
    int                      removed = 0;    // old lines after `first` joined into it
    int                      first_to = 0;   // where old line `first`'s pins go (Enter at column 0 pushes its text down)
    bool                     changed = false;
    [[nodiscard]] int shift() const noexcept { return added - removed; }
};

/// Replace [beg, end) (either order, clamped to the text) with `text`, which
/// may hold newlines. An empty range inserts; empty text deletes.
[[nodiscard]] TextEdit replace_range(std::span<const std::string> lines, TextPos beg, TextPos end, std::string_view text);
/// Backspace: the character before `p`, or the line break before line `p.line`.
[[nodiscard]] TextEdit delete_backward(std::span<const std::string> lines, TextPos p);
/// Delete (C-d): the character after `p`, or the line break at the end of its line.
[[nodiscard]] TextEdit delete_forward(std::span<const std::string> lines, TextPos p);

/// Where old line `line` is after `e`: the same line, shifted, or nothing
/// when it was joined into `e.first` (its text now lives there).
[[nodiscard]] std::optional<int> moved_line(const TextEdit& e, int line) noexcept;
/// Was (new) line `line` rewritten or added by `e`?
[[nodiscard]] bool touched_line(const TextEdit& e, int line) noexcept;
/// A line something is pinned to (a problem), after `e`: joined lines land on
/// `e.first`, where their text went; -1 (gone) stays -1.
[[nodiscard]] int follow_line(const TextEdit& e, int line) noexcept;

/// The version-control view of a buffer as it's edited (diff-hl's gutter):
/// each changed line, its kind, and what it was at the last commit (a
/// modified line's old text; at a removal mark, the removed lines).
struct LineState {
    int                      line = 0;
    ChangeKind               kind = ChangeKind::modified;
    std::vector<std::string> was;
};
/// From the gutter's marks and what the lines were (the sample's history).
[[nodiscard]] std::vector<LineState> line_states(std::span<const ChangedLine> marks, std::span<const LineHistory> history);
/// Follow an edit: lines move; a line edited for the first time remembers
/// what it was (`old` is the text before the edit); lines Enter opens are
/// added; a line edited back to what it was is no longer changed.
void track_edit(std::vector<LineState>& s, const TextEdit& e, std::span<const std::string> old);
/// Views for revert_plan / change_card (valid while `s` lives).
[[nodiscard]] std::vector<LineHistory> history_of(std::span<const LineState> s);

/// Consecutive edits of one kind merge into one undo step, as Emacs
/// amalgamates self-inserts. The label each kind records: "typing" / "deleting".
enum class EditKind : unsigned char { typing, deleting };
[[nodiscard]] std::string_view edit_label(EditKind k) noexcept;
/// The run of edits the last undo step holds: the next edit joins it when it's
/// the same kind, in the same buffer, starting where the run left point, with
/// no other undo step since (`depth` is the history's depth after the run),
/// and the run is shorter than Emacs's 20 keystrokes.
struct EditRun {
    std::string buffer;
    EditKind    kind = EditKind::typing;
    TextPos     end;
    std::size_t depth = 0;
    int         count = 0;
};
[[nodiscard]] bool continues(const std::optional<EditRun>& run, std::string_view buffer, EditKind kind, TextPos start,
                             std::size_t depth) noexcept;
/// Why a buffer won't take typing: "This file is read-only" / "Buffer is read-only: README.md".
[[nodiscard]] std::string read_only_message(std::string_view buffer, bool beginner);

/// Code points ↔ bytes in a line (clamped).
[[nodiscard]] std::size_t col_to_byte(std::string_view line, int col) noexcept;
[[nodiscard]] int code_points(std::string_view line) noexcept;

} // namespace eemacs::core
