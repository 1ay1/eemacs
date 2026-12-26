#pragma once
// eemacs::core — where settings live on disk, the Emacs way.
//
//   ~/.config/eemacs/custom.el   written by the Settings page, as
//                                (custom-set-variables '(SYMBOL VALUE) …)
//   ~/.config/eemacs/init.el     the user's own Lisp; never written by us
//
// Load order: built-in defaults, then custom.el, then init.el — so code the
// user wrote always wins. init.el is RUN when a Lisp engine is linked in (the
// app registers one with set_init_runner: elispp, see elisp/): every
// setting it ends up setting is reported with the line of the top-level form
// that set it, however indirectly. Without an engine (tests, a build with
// EEMACS_ELISP off) init.el is scanned, not run, for the same answer on the
// plain forms. Either way the Settings page shows what init.el sets as "Set
// in init.el" instead of fighting it.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <eemacs/core/settings.hpp>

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

/// The value init.el gives a setting, if any — by its variable, its aliases
/// (`(tab-line-mode t)`), or for the theme `(load-theme 'nord t)`.
[[nodiscard]] std::optional<InitSetting> init_override(const InitScan& scan, Setting s, Frontend f);

/// The symbols init.el is watched for: every setting's variable (both
/// frontends' theme variables) and aliases, except `load-theme`, which is a
/// function and is caught by name.
[[nodiscard]] std::vector<std::string> init_symbols();

/// Where init.el stopped: like Emacs, the first error ends the file and the
/// forms before it keep their effect.
struct InitError {
    int         line = 0;
    std::string message;
};

struct InitResult {
    InitScan                 sets;
    std::optional<InitError> error;
    std::vector<std::string> messages;    // what it said in the echo area, oldest first
    bool                     evaluated = false;   // run by an engine (false: scanned)
};

/// Runs dir/init.el; nullopt if it can't (no engine, no Emacs Lisp found),
/// and the file is scanned instead.
using InitRunner = std::optional<InitResult> (*)(const std::filesystem::path& file);
void set_init_runner(InitRunner r) noexcept;

/// dir/init.el, run if a runner is set, else scanned. A missing file sets nothing.
[[nodiscard]] InitResult read_init(const std::filesystem::path& dir);
/// FILE, run if a runner is set, else scanned. A missing file sets nothing.
[[nodiscard]] InitResult read_init_file(const std::filesystem::path& file);

/// The user's GNU Emacs init file, where GNU's startup looks for it:
/// ~/.emacs, ~/.emacs.el, ~/.emacs.d/init.el, then
/// $XDG_CONFIG_HOME/emacs/init.el (~/.config/emacs/init.el). Empty if none.
[[nodiscard]] std::filesystem::path emacs_init_file();

/// "init.el, line 17: Symbol's value as variable is void: foo" — or for a
/// beginner "Your init.el stopped at line 17: …".
[[nodiscard]] std::string init_error_message(const InitError& e, bool beginner);

} // namespace eemacs::core
