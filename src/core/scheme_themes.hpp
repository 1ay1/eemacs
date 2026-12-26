#pragma once
// eemacs::core — the two halves of the theme catalogue (themes.cpp puts them
// together): the themes drawn by hand, and every terminal colour scheme.

#include <eemacs/core/themes.hpp>

#include <span>
#include <string_view>

namespace eemacs::core {

/// The themes the catalogue states itself, and one of them by name (or by a
/// name it used to have).
[[nodiscard]] std::span<const ThemeSpec> curated_themes() noexcept;
[[nodiscard]] const ThemeSpec* curated_theme(std::string_view name) noexcept;

/// maya's terminal schemes as themes, those the catalogue has by hand left out.
[[nodiscard]] std::span<const ThemeSpec> scheme_themes();

} // namespace eemacs::core
