#pragma once
// eemacs::app — git in the editor window: the project panel's status colours
// and each window's change bars (diff-hl), against HEAD, unsaved edits
// included. git runs at start, on focus and after a save (refresh_git); the
// diff against a buffer reruns only when its document changed.

#include <eemacs/core/git.hpp>
#include <eemacs/core/project.hpp>

#include "editor/model.hpp"

namespace eemacs::app {

/// Re-read `git status` and forget cached HEAD texts (a commit may have
/// moved HEAD). Cheap enough for focus and save.
void refresh_git(Model& m);

/// The change bars for `w` (its buffer `file`, absolute) against HEAD.
void apply_change_bars(Model& m, Window& w, const std::string& file);

/// A file's status letter in the project panel ('M' 'A' '?' ... or 0).
[[nodiscard]] char git_mark(const Model& m, std::size_t tree_index);

/// Scan the project folder again (files added, removed, renamed outside),
/// keeping which folders were open; then refresh git. On focus.
void rescan_project(Model& m);
/// Open the panel's folders down to `file` (absolute), so its row shows.
void reveal_in_tree(Model& m, const std::string& file);

/// Take a scan made elsewhere (a worker, on focus): the new tree, keeping
/// which folders were open, and its git status. Ignored if the project moved.
void adopt_scan(Model& m, std::shared_ptr<const eemacs::core::Project> project, eemacs::core::GitStatus git);

} // namespace eemacs::app
