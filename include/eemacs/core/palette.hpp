#pragma once
// eemacs::core — the command palette's words, for every frontend: what the
// empty field says, the hint under the list, the result count and the key
// hints. The palette reads the same four things the minibuffer does.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/commands.hpp>

namespace eemacs::core {

struct MinibufferView;

enum class PaletteFor : unsigned char { command, buffer, theme, file, problem };

struct PaletteText {
    std::string_view placeholder;   // the empty field: "Type a command — save, split, theme, git…"
    std::string_view hint;          // under the list (may be empty)
    std::string_view action;        // what Enter does: "run", "open", "switch", "apply"
};

[[nodiscard]] PaletteText palette_text(PaletteFor f) noexcept;

/// The palette's words for a Lisp completion category ("command",
/// "project-file", "file", "buffer", "theme", "search"); an unknown one gets
/// an empty placeholder (show the prompt) and "choose".
[[nodiscard]] PaletteText palette_text_for(std::string_view category) noexcept;

/// A minibuffer prompt as a placeholder: "Find file: " → "Find file".
[[nodiscard]] std::string prompt_placeholder(std::string_view prompt);
/// "*vc-dir*" → "Git", "*Help*" → "Help": a buffer that is no file, as a
/// beginner's tab names it.
[[nodiscard]] std::string plain_buffer_name(std::string_view name);

/// "1 result", "12 results", "" for none (the list says "No match").
[[nodiscard]] std::string result_count(int n);

/// "↑↓ select · Enter run · Esc close", the action from palette_text.
[[nodiscard]] std::string palette_keys(PaletteFor f);
/// The same with any action ("open", "go to").
[[nodiscard]] std::string palette_keys(std::string_view action);

/// One candidate as a palette shows it.
struct PaletteRow {
    std::string                text, annotation, keys;
    std::optional<std::string> group;     // a heading (search hits: the file)
    std::vector<int>           matches;   // matched code points of text
    std::optional<Command>     command;   // the one it runs, when the table has it
};

/// The engine's completion rows as a palette lists them: beginners see a
/// command by its title and summary ("Split Right", not
/// split-window-right), keys in the keyboard's notation, and search hits
/// as a line's text under its file. Accepting still goes by the Lisp text.
[[nodiscard]] std::vector<PaletteRow> palette_rows(const MinibufferView& mb, const Naming& n);

} // namespace eemacs::core
