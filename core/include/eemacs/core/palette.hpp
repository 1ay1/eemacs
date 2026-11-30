#pragma once
// eemacs::core — the command palette's words, for every frontend: what the
// empty field says, the hint under the list, the result count and the key
// hints. The palette reads the same four things the minibuffer does.

#include <string>
#include <string_view>

namespace eemacs::core {

enum class PaletteFor : unsigned char { command, buffer, theme, file, problem };

struct PaletteText {
    std::string_view placeholder;   // the empty field: "Type a command — save, split, theme, git…"
    std::string_view hint;          // under the list (may be empty)
    std::string_view action;        // what Enter does: "run", "open", "switch", "apply"
};

[[nodiscard]] PaletteText palette_text(PaletteFor f) noexcept;

/// "1 result", "12 results", "" for none (the list says "No match").
[[nodiscard]] std::string result_count(int n);

/// "↑↓ select · Enter run · Esc close", the action from palette_text.
[[nodiscard]] std::string palette_keys(PaletteFor f);

} // namespace eemacs::core
