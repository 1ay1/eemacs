#pragma once
// eemacs::core — the Lisp every frontend runs at engine start, before
// init.el: a colour display, and the frontend's house themes (deftheme
// files) on `custom-theme-load-path'. Header-only Lisp text, so a frontend's
// library can build it without linking the engine.

#include <cstdlib>
#include <filesystem>
#include <string>

namespace eemacs::core {

/// Where a frontend writes its house themes as deftheme files
/// ($XDG_CACHE_HOME/eemacs/themes, else ~/.cache/eemacs/themes).
[[nodiscard]] inline std::filesystem::path theme_dir() {
    if (const char* x = std::getenv("XDG_CACHE_HOME"); x && *x) return std::filesystem::path(x) / "eemacs" / "themes";
    if (const char* h = std::getenv("HOME"); h && *h) return std::filesystem::path(h) / ".cache" / "eemacs" / "themes";
    return std::filesystem::temp_directory_path() / "eemacs-themes";
}

/// The start-up Lisp: a colour display, and (THEMES non-empty) that folder
/// appended to `custom-theme-load-path' — appended, so a theme Emacs ships
/// (modus-vivendi ...) loads Emacs's own file.
[[nodiscard]] inline std::string faces_setup_lisp(const std::filesystem::path& themes = {}) {
    std::string lisp = "(progn (eemacs--colour-display)";
    if (!themes.empty()) {
        std::string d = "\"";
        for (const char c : themes.string()) {
            if (c == '"' || c == '\\') d += '\\';
            d += c;
        }
        lisp += " (add-to-list 'custom-theme-load-path " + d + "\" t)";
    }
    return lisp + ")";
}

} // namespace eemacs::core
