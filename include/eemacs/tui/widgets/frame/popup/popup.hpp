#pragma once
// Frame › Popup
//
// Everything that floats over the frame is one alternative of `Popup`,
// placed by one alternative of `Anchor`. Both are closed sum types, so the
// Frame's placement code is an exhaustive visit — adding a popup that the
// Frame doesn't know how to size is a compile error, not a blank screen.
//
//     Popup  ::= Menu | CompletionPopup | WhichKey | Transient | Tooltip
//     Anchor ::= Below{Target}       dropdown under a painted target
//              | AtCell{Cell, side}  context menu / help-echo at the pointer
//              | AtPoint{WindowId}   corfu / eldoc at a window's cursor
//              | BottomEdge{}        which-key / transient, full width, over the echo area
//
// Anchors to painted things resolve through maya's hit registry (the rect
// the target occupied last frame), so a popup follows its anchor through
// resizes and layout changes with no coordinate bookkeeping.

#include <cstdint>
#include <variant>

#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/pointer.hpp>
#include <eemacs/tui/input/target.hpp>
#include <eemacs/tui/widgets/frame/popup/chooser/chooser.hpp>
#include <eemacs/tui/widgets/frame/popup/completion_popup/completion_popup.hpp>
#include <eemacs/tui/widgets/frame/popup/menu/menu.hpp>
#include <eemacs/tui/widgets/frame/popup/palette/palette.hpp>
#include <eemacs/tui/widgets/frame/popup/tooltip/tooltip.hpp>
#include <eemacs/tui/widgets/frame/popup/transient/transient.hpp>
#include <eemacs/tui/widgets/frame/popup/which_key/which_key.hpp>

namespace eemacs::tui {

using Popup = std::variant<Menu, CompletionPopup, WhichKey, Transient, Tooltip, Chooser, Palette>;

namespace anchor {
enum class Side : std::uint8_t { below, above, right, left, over };
struct Below      { Target target; };
struct AtCell     { Cell cell; Side side = Side::below; };
struct AtPoint    { WindowId window; };
struct BottomEdge {};
struct Centered   {};   // a dialog in the middle of the screen
struct TopCentre  { int row = 2; };   // centred across, `row` rows from the top (the palette)
} // namespace anchor

using Anchor = std::variant<anchor::Below, anchor::AtCell, anchor::AtPoint, anchor::BottomEdge, anchor::Centered,
                            anchor::TopCentre>;

struct Layer {
    Popup  popup;
    Anchor anchor;
};

namespace popup_detail {
template <class V> struct all_sized;
template <class... Ts> struct all_sized<std::variant<Ts...>>
    : std::bool_constant<(SizedWidget<Ts> && ...)> {};
static_assert(all_sized<Popup>::value,
              "every popup must know its extent — floats clamp and flip against it");
} // namespace popup_detail

} // namespace eemacs::tui
