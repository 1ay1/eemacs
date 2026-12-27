#pragma once
// Frame › Popup
//
// Everything that floats is one alternative of `Popup`, placed by one
// alternative of `Anchor`. Both are closed sums, so the Frame's placement is
// an exhaustive visit: a popup the Frame cannot place is a compile error.
//
//     Popup  ::= Menu | CompletionPopup | WhichKey | Transient | Tooltip
//     Anchor ::= Below{Target}     a dropdown under a painted target (a menu title)
//              | At{point}         a context menu / help-echo at the pointer
//              | AtPoint{window}   corfu / eldoc at a window's cursor
//              | Docked{}          which-key / transient, full width, over the echo area
//
// mayag lays overlays out AFTER the main tree against the anchor's real
// rect, flips them when there is no room and slides them back on screen —
// so a popup follows its anchor through every resize and layout change.

#include <optional>
#include <variant>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/popup/chooser/chooser.hpp>
#include <eemacs/gui/widgets/frame/popup/completion_popup/completion_popup.hpp>
#include <eemacs/gui/widgets/frame/popup/drag_ghost/drag_ghost.hpp>
#include <eemacs/gui/widgets/frame/popup/drop_zone/drop_zone.hpp>
#include <eemacs/gui/widgets/frame/popup/find_bar/find_bar.hpp>
#include <eemacs/gui/widgets/frame/popup/menu/menu.hpp>
#include <eemacs/gui/widgets/frame/popup/palette/palette.hpp>
#include <eemacs/gui/widgets/frame/popup/tooltip/tooltip.hpp>
#include <eemacs/gui/widgets/frame/popup/transient/transient.hpp>
#include <eemacs/gui/widgets/frame/popup/which_key/which_key.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/theme_grid/theme_grid.hpp>

namespace eemacs::gui {

using Popup = std::variant<Menu, CompletionPopup, WhichKey, Transient, Tooltip, Palette, Chooser, FindBar, ThemeMenu, DropZone, DragGhost>;

namespace anchor {
struct Below   { Target target; };
struct At      { std::optional<mayag::Vec2> point; };   // nullopt: at the pointer
struct Under   { mayag::Rect rect; };   // under this part of the window (a word in the text); over it when there is no room below
struct AtPoint { WindowId window; float back = 0; bool above = false; };   // back: this far left of the cursor (where the word being completed starts)
struct AbovePoint { WindowId window; float shift = 0; };   // signature help: over the cursor's line (completion goes below)
struct Docked  {};
struct OverWindow { WindowId window; };   // over the top-right corner of a window's text
struct Exactly { mayag::Vec2 at; };   // its corner here, in the window: never flipped (a drop zone on its pane)
} // namespace anchor

using Anchor = std::variant<anchor::Below, anchor::At, anchor::Under, anchor::AtPoint, anchor::AbovePoint, anchor::Docked, anchor::OverWindow, anchor::Exactly>;

struct Float {
    Popup  popup;
    Anchor anchor;
};

/// The overlay layer a popup lives on (its id: a click outside → Left{id}).
[[nodiscard]] Layer layer_of(const Popup& p) noexcept;

namespace popup_detail {
template <class V> struct all_widgets;
template <class... Ts> struct all_widgets<std::variant<Ts...>> : std::bool_constant<(Widget<Ts> && ...)> {};
static_assert(all_widgets<Popup>::value, "every popup must be a widget");
} // namespace popup_detail

} // namespace eemacs::gui
