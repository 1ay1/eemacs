#pragma once
// eemacs::core — quitting with unsaved edits: the question both frontends
// ask (a dialog with "Keep editing" / "Quit without saving"), worded for
// beginners or in Emacs's own terms, and what Save says.

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/setup.hpp>

namespace eemacs::core {

/// The dialog: option 0 keeps editing (the default: Enter / Esc are safe),
/// option 1 quits and drops the edits. `files` names the edited files.
[[nodiscard]] SetupQuestion quit_question(std::span<const std::string> files, bool beginner);

/// What Save says. The preview keeps edits in memory; nothing is written.
[[nodiscard]] std::string save_message(std::string_view file, bool beginner);
/// Save with nothing to save.
[[nodiscard]] std::string nothing_to_save(bool beginner);

/// "text_area.cpp", "text_area.cpp and README.md", "3 files".
[[nodiscard]] std::string files_phrase(std::span<const std::string> files);

} // namespace eemacs::core
