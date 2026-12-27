#pragma once
// eemacs::gui — what a widget IS.
//
// A widget is an aggregate of props plus a const, total
//
//     mayag::Node view(const mayag::Ctx&) const
//
// No widget owns state, reads a global, or names a literal colour: props in,
// tree out. Hover, press and focus are NOT props here (unlike the TUI): the
// mayag cascade resolves `hovered(...)` / `pressed(...)` styles against the
// laid-out tree each frame and springs between them, so a widget describes
// how it looks in every state once and never asks which state it is in.
//
// The Ctx is the frame's window facts — the theme, the text measurer, the
// overlay layer. `Look` (look.hpp) carries the font metrics every surface
// shares, measured once per frame by the Frame.

#include <concepts>

#include <mayag/mayag.hpp>

#include <eemacs/gui/core/geometry.hpp>

namespace eemacs::gui {

using mayag::Ctx;
using mayag::Node;

template <class W>
concept Widget = std::copy_constructible<W> && requires(const W& w, const Ctx& c) {
    { w.view(c) } -> std::same_as<Node>;
};

/// A widget that is drawn around what it is given: a row around its cells, a
/// card around its rows, the dimmed backdrop around a panel. Its view takes
/// those (built by other widgets) after the context.
template <class W, class... Inside>
concept Container = std::copy_constructible<W> && requires(const W& w, const Ctx& c, Inside... inside) {
    { w.view(c, std::move(inside)...) } -> std::same_as<Node>;
};

/// Widgets that float (popups) must know their size before layout so the
/// overlay layer can place, flip and clamp them.
template <class W>
concept SizedWidget = Widget<W> && requires(const W& w, const Ctx& c) {
    { w.extent(c) } -> std::same_as<mayag::Vec2>;
};

} // namespace eemacs::gui
