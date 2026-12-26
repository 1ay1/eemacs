#pragma once
// eemacs::core — what git says about a project, and how a buffer differs
// from the committed file (the gutter's change bars, diff-hl's job).
//
// Status and the committed text come from the git command (status
// --porcelain, show HEAD:path), run when a frontend asks: at start, when the
// window gains focus, after a save. The diff against the buffer is computed
// here, on the buffer's current text, so unsaved edits show too.

#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/changes.hpp>

namespace eemacs::core {

/// Path (relative to the root, '/'-separated) -> 'M' modified, 'A' added
/// (staged new), '?' untracked, 'D' deleted, 'R' renamed, 'U' conflicted.
/// Folders above a changed file are 'M' too, so a closed folder shows it.
using GitStatus = std::map<std::string, char, std::less<>>;

/// `git status` for the repository at `root`; empty outside git.
[[nodiscard]] GitStatus git_status(const std::filesystem::path& root);

/// The committed text of `rel` (HEAD), split into lines; nullopt when the
/// file isn't in HEAD (new, untracked) or there's no git.
[[nodiscard]] std::optional<std::vector<std::string>> git_head_lines(const std::filesystem::path& root,
                                                                     std::string_view rel);

/// Lines of `now` that differ from `before`, as diff-hl marks them: lines
/// inserted are `added`, lines replaced are `modified`, and where lines were
/// deleted the next line gets a `removed` mark. A common prefix and suffix
/// are skipped first, so an edit in a 100k-line file costs only what it
/// touches; the middle is diffed by LCS (Myers), capped for huge rewrites.
template <class Lines>
[[nodiscard]] std::vector<ChangedLine> line_changes(std::span<const std::string> before, const Lines& now);

namespace detail {
[[nodiscard]] std::vector<ChangedLine> line_changes(std::span<const std::string> before, int now_count,
                                                    std::string_view (*line)(const void*, int), const void* now);
}

template <class Lines>
std::vector<ChangedLine> line_changes(std::span<const std::string> before, const Lines& now) {
    return detail::line_changes(before, now.line_count(),
                                [](const void* p, int i) { return std::string_view(static_cast<const Lines*>(p)->line(i)); },
                                &now);
}

} // namespace eemacs::core
