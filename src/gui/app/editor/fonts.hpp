#pragma once
// eemacs::app — the code font (Settings › Appearance › Code font).

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <mayag/core/font_family.hpp>

namespace eemacs::app {

/// The options of Setting::code_font whose family is installed here (0,
/// "Automatic", always), in the setting's order.
[[nodiscard]] const std::vector<int>& installed_code_fonts();
/// Draw code in option `choice` of Setting::code_font: at startup, before
/// anything was drawn (a running window asks code_font_wanted instead).
void use_code_font(int choice);
/// The family to load (mayag::LoadFont) for option `choice`, when it isn't
/// the one code is drawn in; asked once per change.
[[nodiscard]] std::optional<std::string> code_font_wanted(int choice);
/// The same three for Setting::ui_font, the typeface of the chrome.
[[nodiscard]] const std::vector<int>& installed_ui_fonts();
void use_ui_font(int choice);
[[nodiscard]] std::optional<std::string> ui_font_wanted(int choice);
/// Goes up whenever the faces code is drawn in change (a terminal's rows are drawn again).
[[nodiscard]] std::uint64_t code_font_generation() noexcept;

/// How far under the top of its box a line of text `line` high has its
/// baseline, in the face `role` is drawn in now.
[[nodiscard]] float first_baseline(mayag::FontFamily role, float size, float line);

} // namespace eemacs::app
