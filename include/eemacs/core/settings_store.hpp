#pragma once
// eemacs::core — settings ⇄ custom.el ⇄ init.el, for any frontend.
//
// A frontend describes how to read and write each setting in its model
// (SettingsAccess); this does the rest: what to save in custom.el, what to
// restore from it, and which settings init.el takes over. Load order is
// Emacs's: defaults, then custom.el, then init.el — init.el wins, and a
// setting it sets is locked on the Settings page (and never written to
// custom.el, so custom.el only ever holds what the page decided).

#include <functional>
#include <map>
#include <span>
#include <string>
#include <vector>

#include <eemacs/core/config.hpp>
#include <eemacs/core/settings.hpp>

namespace eemacs::core {

struct SettingsAccess {
    Frontend                         frontend = Frontend::gui;
    std::span<const Setting>         offered;       // the settings this frontend draws
    std::function<int(Setting)>      get;
    std::function<void(Setting, int)> set;
    std::vector<std::string>         theme_names;   // index = the theme setting's value
};

/// Settings init.el sets: which, and on which line.
using Locks = std::map<Setting, InitSetting>;

/// The model's settings as custom.el variables (locked ones left out).
[[nodiscard]] Config snapshot_settings(const SettingsAccess& a, const Locks& locks = {});
/// Apply custom.el; false if it holds no saved setup (a first run).
/// The profile goes first: switching it reshapes the layout.
bool restore_settings(const SettingsAccess& a, const Config& c);
/// Apply what init.el sets, after custom.el; returns the locks.
Locks apply_init(const SettingsAccess& a, const InitScan& scan);
/// The file to write: what was loaded, with this frontend's unlocked
/// settings updated (another frontend's entries are kept).
[[nodiscard]] Config merged_for_save(const Config& loaded, const SettingsAccess& a, const Locks& locks);

/// "Set in init.el, line 14" — the note a locked setting shows.
[[nodiscard]] std::string lock_note(const InitSetting& s);

} // namespace eemacs::core
