#pragma once
// eemacs::core — where settings live on disk, the Emacs way.
//
//   ~/.config/eemacs/custom.el   written by the Settings page, as
//                                (custom-set-variables '(SYMBOL VALUE) …)
//   ~/.config/eemacs/init.el     the user's own Lisp; never written by us
//
// Load order: built-in defaults, then custom.el, then init.el — so code the
// user wrote always wins. A real Emacs (and eemacs's Lisp core, once it
// runs) loads custom.el unchanged. Until then, init.el is scanned, not
// run: the Settings page learns which settings init.el sets (and on which
// line) and shows them as "Set in init.el" instead of fighting it.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "settings.hpp"

namespace eemacs::core {

/// custom.el's variables: symbol → value, as Lisp source ("'relative", "t").
/// Entries this version doesn't know are kept, so GUI and terminal (and a
/// newer eemacs) can share the file.
struct Config {
    std::map<std::string, std::string, std::less<>> values;

    [[nodiscard]] std::optional<std::string> get(std::string_view symbol) const;
    void set(std::string_view symbol, std::string lisp_value);
    void erase(std::string_view symbol);
    void merge(const Config& over);   // `over`'s entries win
    bool operator==(const Config&) const = default;
};

/// Every `(custom-set-variables …)` form in `text`.
[[nodiscard]] Config      parse_custom(std::string_view text);
/// A custom.el an Emacs user would recognise.
[[nodiscard]] std::string format_custom(const Config& c);

/// $EEMACS_CONFIG_DIR, else $XDG_CONFIG_HOME/eemacs, else ~/.config/eemacs.
/// Empty if none of those can be formed.
[[nodiscard]] std::filesystem::path config_dir();

/// dir/custom.el; a missing file is an empty config. An older settings.conf
/// in the same folder is read once if there is no custom.el yet.
[[nodiscard]] Config load_custom(const std::filesystem::path& dir);
/// Creates the folder; writes through a temporary file. False if it couldn't.
bool save_custom(const std::filesystem::path& dir, const Config& c);

/// What init.el sets: a symbol (or a mode / theme call) → its value as
/// Lisp, and the line it is on. Last one wins, like evaluation order.
struct InitSetting {
    std::string lisp;
    int         line = 0;
};
using InitScan = std::map<std::string, InitSetting, std::less<>>;

[[nodiscard]] InitScan scan_init(std::string_view text);
/// dir/init.el, scanned; a missing file sets nothing.
[[nodiscard]] InitScan load_init(const std::filesystem::path& dir);

/// The value init.el gives a setting, if any — by its variable, its aliases
/// (`(tab-line-mode t)`), or for the theme `(load-theme 'nord t)`.
[[nodiscard]] std::optional<InitSetting> init_override(const InitScan& scan, Setting s, Frontend f);

} // namespace eemacs::core
