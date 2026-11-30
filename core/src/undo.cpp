#include <eemacs/core/undo.hpp>

namespace eemacs::core {

std::string undo_message(std::string_view label, bool redo, bool beginner) {
    if (!beginner) return redo ? "Redo" : "Undo";
    return std::string(redo ? "Redid " : "Undid ") + std::string(label);
}

std::string nothing_to_undo(bool redo, bool beginner) {
    if (beginner) return redo ? "Nothing to redo" : "Nothing to undo";
    return redo ? "No further redo information" : "No further undo information";
}

std::string revert_label(int lines) {
    return "putting back " + std::to_string(lines) + (lines == 1 ? " line" : " lines");
}

} // namespace eemacs::core
