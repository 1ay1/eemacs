#pragma once
// eemacs::core — the settings file: plain `key = value` lines that both
// frontends read at launch and write after a change. It holds what the
// Settings page and the first-run question decide (no Lisp: an Emacs user's
// init.el stays theirs). Keys a frontend doesn't know are kept as they are,
// so the GUI and the terminal can share one file.
//
//   # eemacs settings
//   emacs_mode = 0
//   line_numbers = 1
//   gui.theme = nord

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace eemacs::core {

struct Config {
    std::map<std::string, std::string, std::less<>> values;

    [[nodiscard]] std::optional<std::string> get(std::string_view key) const;
    [[nodiscard]] std::optional<int> get_int(std::string_view key) const;
    void set(std::string_view key, std::string value);
    void merge(const Config& over);   // `over`'s keys win
    bool operator==(const Config&) const = default;
};

[[nodiscard]] Config      parse_config(std::string_view text);
[[nodiscard]] std::string format_config(const Config& c);

/// $EEMACS_CONFIG, else $XDG_CONFIG_HOME/eemacs/settings.conf, else
/// ~/.config/eemacs/settings.conf. Empty if none of those can be formed.
[[nodiscard]] std::filesystem::path default_config_path();

/// A missing or unreadable file is an empty config.
[[nodiscard]] Config load_config(const std::filesystem::path& p);
/// Creates the folder; writes through a temporary file so a crash never
/// leaves half a file. False if it couldn't.
bool save_config(const std::filesystem::path& p, const Config& c);

} // namespace eemacs::core
