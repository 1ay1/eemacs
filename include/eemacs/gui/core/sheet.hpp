#pragma once
// eemacs::gui — the style sheet: every recurring look, stated once.
//
// A class describes an element in EVERY state — at rest, under the pointer,
// pressed, selected, switched off — and mayag's cascade picks the state each
// frame and springs between them, so a widget never asks "am I hovered?".
// A widget only says what it IS (`| sheet::row | selected(is_current)`).
//
// All colours are faces (late-bound to the theme), all radii and depths are
// the theme's own tokens, and every transition rides the theme's motion: the
// Corners, Shadows and Animations settings reshape every class at once.

#include <mayag/mayag.hpp>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui::sheet {

using namespace mayag::dsl;
namespace state = mayag::state;

/// A clickable chip in a bar (a status segment, a crumb, a menu's title).
inline constexpr auto chip = styles(
    radius(mayag::var::radius_sm), pointer_cursor,
    hovered(bg(face::bg_hover)),
    pressed(bg(face::fade(face::fg_accent, 0.18f))),
    when(state::selected, bg(face::bg_selected)),
    transition());

/// A row of a list: a file in the tree, a menu's item, a candidate. It is
/// washed under the pointer, filled when it is the one chosen (`selected`),
/// tinted when the keyboard is on it (`flag<0>`), faint when it can't be used.
inline constexpr auto row = styles(
    radius(mayag::var::radius_sm), pointer_cursor,
    hovered(bg(face::bg_hover)),
    when(state::flag<0>, bg(face::fade(face::fg_accent, 0.12f))),
    when(state::selected, bg(face::bg_selected)),
    pressed(bg(face::bg_selected)),
    when(state::disabled, opacity(0.5f)),
    transition());

/// A row of what floats (the palette, a menu, a completion list): the one chosen
/// is a quiet lift of the ground, so its words and its keys read as the others' do.
inline constexpr auto pick = styles(
    radius(mayag::var::radius_sm), pointer_cursor,
    hovered(bg(face::fade(face::fg_default, 0.055f))),
    when(state::flag<0>, bg(face::fade(face::fg_accent, 0.12f))),
    when(state::selected, bg(face::fade(face::fg_default, 0.11f))),
    pressed(bg(face::fade(face::fg_default, 0.15f))));

/// A small square icon button (close ×, +).
inline constexpr auto icon_button = styles(
    radius(mayag::var::radius_sm), pointer_cursor,
    hovered(bg(face::fade(face::fg_default, 0.12f))),
    pressed(bg(face::fade(face::fg_default, 0.20f)), scale(0.94f)),
    when(state::selected, bg(face::fade(face::fg_accent, 0.16f))),
    transition());

/// A worded button: quiet until the pointer is on it, and it gives a little
/// when pressed.
inline constexpr auto button = styles(
    radius(mayag::var::radius_sm), pointer_cursor,
    bg(face::fade(face::fg_default, 0.08f)),
    hovered(bg(face::fade(face::fg_default, 0.14f))),
    pressed(bg(face::fade(face::fg_default, 0.20f)), scale(0.98f)),
    when(state::disabled, opacity(0.45f)),
    transition());

/// The one button that is the point of its panel (Commit, Install).
inline constexpr auto button_primary = styles(
    radius(mayag::var::radius_sm), pointer_cursor,
    bg(face::fg_accent),
    hovered(bg(face::fade(face::fg_accent, 0.88f))),
    pressed(bg(face::fade(face::fg_accent, 0.76f)), scale(0.98f)),
    when(state::disabled, opacity(0.45f)),
    transition());

/// A card that is a button (the start page's actions, a choice in a dialog).
inline constexpr auto card_button = styles(
    pointer_cursor,
    bg(face::fade(face::fg_default, 0.035f)), border(1, face::line_border),
    hovered(bg(face::bg_hover), border(1, face::fade(face::fg_accent, 0.55f))),
    pressed(bg(face::fade(face::fg_accent, 0.14f)), scale(0.99f)),
    transition());

/// A field text is typed into: its edge takes the accent while it has the keys.
inline constexpr auto field = styles(
    radius(mayag::var::radius_sm),
    bg(face::fade(face::fg_default, 0.05f)), border(1, face::line_border),
    hovered(border(1, face::line_strong)),
    when(state::selected, border(1, face::fade(face::fg_accent, 0.75f))),
    transition());

/// A key cap: `C-x`, `M-x`, `RET`.
inline constexpr auto kbd = styles(
    pad(1, 6), radius(mayag::var::radius_sm), bg(face::fade(face::fg_default, 0.08f)));

/// A floating surface (menu, corfu, which-key, tooltip): it rises into place.
inline constexpr auto popup = styles(
    bg(face::bg_popup), border(1, face::fade(face::fg_default, 0.14f)), elevation(mayag::var::depth(24)),
    starting(opacity(0.0f), translate(0, -4)),
    transition());

/// A group of rows on a page: one quiet card.
inline constexpr auto card = styles(
    bg(face::fade(face::fg_default, 0.025f)), border(1, face::line_border));

} // namespace eemacs::gui::sheet
