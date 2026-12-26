#pragma once
// eemacs::core — the start page's words, for every frontend: the tagline,
// the START rows (command, title, what it does, its keys) and the footer
// link. Each frontend only picks icons and draws; a click runs the row's
// command (Lisp's symbol, through core::command_lisp).

#include <string>
#include <vector>

#include <eemacs/core/commands.hpp>

namespace eemacs::core {

struct WelcomeRow {
    Command     command;
    std::string title;     // "Command Palette" / "execute-extended-command"
    std::string summary;   // what it does
    std::string keys;      // "Ctrl+Shift+P", "" for none
};

struct Welcome {
    std::string             tagline;
    std::vector<WelcomeRow> rows;          // the START list
    std::string             footer;        // "Coming from Emacs?"
    std::string             footer_link;   // "Turn on Emacs Mode"
    Command                 footer_command = Command::toggle_profile;
};

/// The start page for a naming. `terminal`: a terminal's shorter tagline.
[[nodiscard]] Welcome welcome(const Naming& n, bool terminal);

} // namespace eemacs::core
