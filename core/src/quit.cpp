// eemacs::core — quitting with unsaved edits.

#include <eemacs/core/quit.hpp>

namespace eemacs::core {

std::string files_phrase(std::span<const std::string> files) {
    if (files.empty()) return "your files";
    if (files.size() == 1) return files[0];
    if (files.size() == 2) return files[0] + " and " + files[1];
    return std::to_string(files.size()) + " files";
}

SetupQuestion quit_question(std::span<const std::string> files, bool beginner) {
    const std::string what = files_phrase(files);
    if (!beginner)
        return {
            .title = "Modified buffers exist; exit anyway?",
            .subtitle = "The changes are only in memory (UI demo: nothing is written to disk).",
            .hint = "C-x C-s first to keep them.",
            .options = {
                {"No", "Go back to the buffers.", {"Unsaved: " + what}},
                {"Yes", "Exit and discard the changes.", {}},
            },
        };
    return {
        .title = "Quit with unsaved changes?",
        .subtitle = "You changed something you haven't saved yet.",
        .hint = "Save first to keep your changes.",
        .options = {
            {"Keep editing", "Go back. Nothing is lost.", {"Unsaved: " + what}},
            {"Quit without saving", "Close eemacs and drop the changes.", {}},
        },
    };
}

std::string save_message(std::string_view file, bool beginner) {
    if (beginner) return "Saved " + std::string(file) + " (this preview keeps it in memory; no file on disk changes)";
    return "Wrote " + std::string(file) + " (UI demo: in memory only)";
}

std::string nothing_to_save(bool beginner) {
    return beginner ? "Nothing to save \u2014 no changes since the last save" : "(No changes need to be saved)";
}

} // namespace eemacs::core
