#pragma once
// eemacs::core — what a terminal's tab is called: the program running in it,
// by the title it gave itself or the command it was started as.

#include <span>
#include <string>
#include <string_view>

namespace eemacs::core {

/// A program's window title as a tab says it: without the mark some put in
/// front ("✳ Fix the parser", "⠂ Fix the parser"), which tells how it is
/// getting on. `busy`: that mark is a spinner (Braille), so it is working.
struct ProgramTitle {
    std::string text;
    bool        busy = false;
};
[[nodiscard]] ProgramTitle program_title(std::string_view title);

/// The name of the program a command line runs: "claude" for
/// "node /usr/bin/claude --resume", "top" for "/usr/bin/top". "" for none.
[[nodiscard]] std::string program_name(std::span<const std::string> argv);

} // namespace eemacs::core
