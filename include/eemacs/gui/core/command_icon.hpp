#pragma once
// eemacs::gui — the picture of a command, before its name in the palette.

#include <mayag/widget/icons.hpp>

#include <eemacs/core/commands.hpp>

namespace eemacs::gui {

/// Its own where one says it at a glance, else its category's.
[[nodiscard]] mayag::dsl::Icon command_icon(core::Command c) noexcept;

} // namespace eemacs::gui
