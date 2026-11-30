#pragma once
// eemacs::core — the first-run question, "how do you want to use eemacs?",
// worded once for every frontend. Option 0 is the beginner setup, option 1
// the Emacs setup (Profile order).

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

struct SetupOption {
    std::string_view         title;     // "I'm new to Emacs"
    std::string_view         summary;   // one sentence
    std::vector<std::string> points;    // what you get, as short bullets
};

struct SetupQuestion {
    std::string_view         title;
    std::string_view         subtitle;
    std::string_view         hint;      // "You can switch any time in Settings."
    std::vector<SetupOption> options;   // [beginner, emacs]
};

/// `cmd_keys`: the frontend has ⌘ accelerators (a GUI on a Mac).
[[nodiscard]] SetupQuestion setup_question(bool cmd_keys);

/// What the echo area says once a setup is picked; `palette_keys` is how
/// the palette is opened in the chosen naming ("⇧⌘P", "Alt+X").
[[nodiscard]] std::string setup_message(int option, std::string_view palette_keys);

} // namespace eemacs::core
