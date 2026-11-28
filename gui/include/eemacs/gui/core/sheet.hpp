#pragma once
// eemacs::gui — the style sheet: every recurring look, stated once.
//
// mayag classes describe an element in EVERY state (rest, hover, press);
// the cascade picks the state each frame and springs between them, so
// widgets never ask "am I hovered?". All colours are faces (late-bound).

#include <mayag/mayag.hpp>

#include "../face/face.hpp"

namespace eemacs::gui::sheet {

using namespace mayag::dsl;

/// A clickable chip in a bar (tabs, crumbs, mode-line segments, menu titles).
inline constexpr auto chip = styles(
    radius(6), pointer_cursor,
    hovered(bg(face::bg_hover)),
    pressed(bg(face::fade(face::fg_accent, 0.18f))),
    transition());

/// A row in a popup / completion list.
inline constexpr auto row = styles(
    radius(6), pointer_cursor,
    hovered(bg(face::bg_hover)),
    pressed(bg(face::bg_selected)),
    transition());

/// A small square icon button (close ×, +).
inline constexpr auto icon_button = styles(
    radius(5), pointer_cursor,
    hovered(bg(face::fade(face::fg_default, 0.12f))),
    pressed(bg(face::fade(face::fg_default, 0.20f))),
    transition());

/// A key cap: `C-x`, `M-x`, `RET`.
inline constexpr auto kbd = styles(
    pad(1, 6), radius(4), bg(face::fade(face::fg_default, 0.07f)),
    border(1, face::fade(face::fg_default, 0.10f)));

/// A floating surface (menu, corfu, which-key, tooltip).
inline constexpr auto popup = styles(
    bg(face::bg_popup), border(1, face::line_strong), elevation(18),
    starting(opacity(0.0f), translate(0, -4)),
    transition());

} // namespace eemacs::gui::sheet
