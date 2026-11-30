#pragma once
// demo — messages and the reducer.

#include "demo/commands.hpp"

namespace demo {

struct KeyMsg    { mayag::KeyEvent ev; };
struct Typed     { std::string text; };
struct Click     { mayag::Clicked g; };
struct Press     { mayag::Pressed g; };
struct Drag      { mayag::Dragged g; };
struct Wheel     { mayag::Scrolled g; };
struct Enter     { std::uint64_t node; };
struct Dismissed { std::uint64_t node; };   // a click outside an overlay
struct Resized   { mayag::Vec2 size; };
struct Quit      {};

using Msg = std::variant<KeyMsg, Typed, Click, Press, Drag, Wheel, Enter, Dismissed, Resized, Quit>;
using Cmd = mayag::Cmd<Msg>;

[[nodiscard]] Cmd update(Model& m, const KeyMsg& k);
[[nodiscard]] Cmd update(Model& m, const Typed& t);
[[nodiscard]] Cmd update(Model& m, const Click& c);
[[nodiscard]] Cmd update(Model& m, const Press& p);
[[nodiscard]] Cmd update(Model& m, const Drag& d);
[[nodiscard]] Cmd update(Model& m, const Wheel& w);
[[nodiscard]] Cmd update(Model& m, const Enter& e);
[[nodiscard]] Cmd update(Model& m, const Dismissed& d);

/// Every surface (menu, M-x, which-key, context menu, keys) funnels here.
[[nodiscard]] Cmd run(Model& m, Command c);
[[nodiscard]] Cmd accept(Model& m);
[[nodiscard]] Cmd activate_menu(Model& m, MenuId id, int i);
/// Item `item` of the project panel's right-click menu for row `row`.
[[nodiscard]] Cmd activate_tree_menu(Model& m, int row, int item);

} // namespace demo
