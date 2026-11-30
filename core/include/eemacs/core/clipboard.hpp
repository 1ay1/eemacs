#pragma once
// eemacs::core — what goes on the clipboard. The frontends own the clipboard
// itself (the terminal writes OSC 52, the GUI the system pasteboard); here
// is only what to put there and what the echo area says about it.

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <eemacs/core/tree_menu.hpp>

namespace eemacs::core {

/// The text between two buffer positions (line, code-point column; either
/// order), lines joined with '\n'. `line(i)` returns line i without its
/// newline.
[[nodiscard]] std::string region_text(const std::function<std::string_view(int)>& line, int line_a, int col_a,
                                      int line_b, int col_b);

/// What a project-panel action copies: the absolute path for Copy Path, the
/// project-relative one for Copy Relative Path, nothing for the rest.
/// `path` is relative to the project root.
[[nodiscard]] std::optional<std::string> tree_clipboard(TreeAction a, std::string_view path);

/// "Copied 3 lines" / "Copied 12 characters" (beginners), Emacs's own
/// "Saved text to the kill ring" otherwise; "" for nothing copied.
[[nodiscard]] std::string copy_message(std::string_view text, bool beginner);

} // namespace eemacs::core
