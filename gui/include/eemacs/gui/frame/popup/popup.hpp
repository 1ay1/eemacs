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

#include "../../core/target.hpp"
#include "chooser/chooser.hpp"
#include "completion_popup/completion_popup.hpp"
#include "find_bar/find_bar.hpp"
#include "menu/menu.hpp"
#include "palette/palette.hpp"
#include "tooltip/tooltip.hpp"
#include "transient/transient.hpp"
#include "which_key/which_key.hpp"

namespace eemacs::gui {

using Popup = std::variant<Menu, CompletionPopup, WhichKey, Transient, Tooltip, Palette, Chooser, FindBar>;

namespace anchor {
struct Below   { Target target; };
struct At      { std::optional<mayag::Vec2> point; };   // nullopt: at the pointer
struct AtPoint { WindowId window; };
struct AbovePoint { WindowId window; };   // signature help: over the cursor's line (completion goes below)
struct Docked  {};
struct OverWindow { WindowId window; };   // over the top-right corner of a window's text
} // namespace anchor

using Anchor = std::variant<anchor::Below, anchor::At, anchor::AtPoint, anchor::AbovePoint, anchor::Docked, anchor::OverWindow>;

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
