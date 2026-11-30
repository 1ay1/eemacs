#pragma once
// eemacs::core — workspace tabs (Emacs tab-bar-mode): the list of tab names
// and which one is current, with the operations C-x t binds. Both frontends
// keep a Tabs in their model and draw it in their tab bar.

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

struct Tabs {
    std::vector<std::string> names{"main"};
    int                      current = 0;

    /// tab-new: a new tab after the current one, named "tab N" (the first free N), made current.
    void add();
    /// tab-close: close the current tab (never the last); the one to its left
    /// becomes current, as Emacs does. False when it's the only tab.
    bool close();
    /// tab-close-other: keep only the current tab. Returns how many closed.
    int close_others();
    /// tab-next / tab-previous, wrapping.
    void next();
    void previous();
    /// Select tab i (clamped).
    void select(int i);
    /// tab-rename: the current tab's name (ignored if empty).
    void rename(std::string_view name);

    [[nodiscard]] const std::string& current_name() const { return names[static_cast<std::size_t>(current)]; }
};

/// What the echo area says after a tab command, e.g. "Tab 2 of 3: notes".
[[nodiscard]] std::string tab_message(const Tabs& t, bool beginner);

} // namespace eemacs::core
