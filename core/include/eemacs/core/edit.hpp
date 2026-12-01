#pragma once
// eemacs::core — editing a buffer's lines, for both frontends: replace a
// range with text (typing, Enter, Backspace, Delete and typing over a
// selection are all this), and say how the lines moved so whatever is
// pinned to a line (change marks, problems, breakpoints) can follow.
// Columns are code points, as everywhere in eemacs.

#include <concepts>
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

/// What an edit did. Lines before `first` are untouched; old lines
/// [first, first + removed] were replaced by `lines` (added + 1 of them);
/// everything after moved by `shift`. Only the replaced lines are held: an
/// edit to a 100k-line file carries one or two strings, never the file.
struct TextEdit {
    std::vector<std::string> lines;          // the new lines first .. first + added
    TextPos                  point;          // after the inserted text
    int                      first = 0;
    int                      added = 0;      // new lines after `first`
    int                      removed = 0;    // old lines after `first` joined into it
    int                      first_to = 0;   // where old line `first`'s pins go (Enter at column 0 pushes its text down)
    bool                     changed = false;
    [[nodiscard]] int shift() const noexcept { return added - removed; }
    /// New line `first + k` (k in [0, added]).
    [[nodiscard]] const std::string& new_line(int k) const { return lines[static_cast<std::size_t>(k)]; }
};

/// Where an edit reads the text from: anything with a line count and line i.
/// (A Document, or a vector of strings.)
template <class T>
concept LineSource = requires(const T& t, int i) {
    { t.line_count() } -> std::convertible_to<int>;
    { t.line(i) } -> std::convertible_to<std::string_view>;
};

/// A vector of lines as a LineSource (tests, small buffers).
struct LineVector {
    std::span<const std::string> v;
    [[nodiscard]] int line_count() const noexcept { return static_cast<int>(v.size()); }
    [[nodiscard]] std::string_view line(int i) const noexcept {
        return i >= 0 && i < line_count() ? std::string_view(v[static_cast<std::size_t>(i)]) : std::string_view{};
    }
};

namespace detail {
struct LineReader {   // type-erased LineSource: the edit math is compiled once
    const void* src;
    int (*count)(const void*);
    std::string_view (*get)(const void*, int);
    [[nodiscard]] int line_count() const { return count(src); }
    [[nodiscard]] std::string_view line(int i) const { return get(src, i); }
};
template <LineSource S> [[nodiscard]] LineReader reader(const S& s) {
    return {&s, [](const void* p) { return static_cast<int>(static_cast<const S*>(p)->line_count()); },
            [](const void* p, int i) { return std::string_view(static_cast<const S*>(p)->line(i)); }};
}
TextEdit replace_range(const LineReader& r, TextPos beg, TextPos end, std::string_view text);
TextEdit delete_backward(const LineReader& r, TextPos p);
TextEdit delete_forward(const LineReader& r, TextPos p);
}  // namespace detail

/// Replace [beg, end) (either order, clamped to the text) with `text`, which
/// may hold newlines. An empty range inserts; empty text deletes. Reads only
/// the two lines at the ends of the range.
template <LineSource S>
[[nodiscard]] TextEdit replace_range(const S& src, TextPos beg, TextPos end, std::string_view text) {
    return detail::replace_range(detail::reader(src), beg, end, text);
}
/// Backspace: the character before `p`, or the line break before line `p.line`.
template <LineSource S> [[nodiscard]] TextEdit delete_backward(const S& src, TextPos p) {
    return detail::delete_backward(detail::reader(src), p);
}
/// Delete (C-d): the character after `p`, or the line break at the end of its line.
template <LineSource S> [[nodiscard]] TextEdit delete_forward(const S& src, TextPos p) {
    return detail::delete_forward(detail::reader(src), p);
}
// a plain vector of lines
[[nodiscard]] inline TextEdit replace_range(std::span<const std::string> lines, TextPos beg, TextPos end, std::string_view text) {
    return replace_range(LineVector{lines}, beg, end, text);
}
[[nodiscard]] inline TextEdit delete_backward(std::span<const std::string> lines, TextPos p) { return delete_backward(LineVector{lines}, p); }
[[nodiscard]] inline TextEdit delete_forward(std::span<const std::string> lines, TextPos p) { return delete_forward(LineVector{lines}, p); }
/// The whole text after `e`, from the text before it (tests and small buffers).
[[nodiscard]] std::vector<std::string> applied(std::span<const std::string> before, const TextEdit& e);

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
/// what it was; lines Enter opens are
/// added; a line edited back to what it was is no longer changed.
/// `was_first_line` is old line e.first (what the edit rewrote).
void track_edit(std::vector<LineState>& s, const TextEdit& e, std::string_view was_first_line);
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
