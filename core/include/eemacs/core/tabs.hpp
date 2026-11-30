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
    std::vector<int>         ids{0};     // stable per tab (parallel to names): what a frontend keys a tab's layout by
    int                      current = 0;
    int                      next_id = 1;

    /// Tabs with these names (ids 0..n-1), the first current.
    [[nodiscard]] static Tabs named(std::vector<std::string> n);
    [[nodiscard]] int current_id() const { return ids[static_cast<std::size_t>(current)]; }

    /// tab-new: a new tab after the current one, named "tab N" (the first free N), made current.
    void add();
    /// tab-close: close the current tab (never the last); the one to its left
    /// becomes current, as Emacs does. False when it's the only tab.
    bool close();
    /// Close tab i (a tab bar's ✕): the current tab stays current unless it's the one closed.
    bool close_at(int i);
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
