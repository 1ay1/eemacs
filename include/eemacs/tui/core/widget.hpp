#pragma once
// eemacs::tui — what a widget IS.
//
// A widget is an aggregate of props plus a const, total `view()` that turns
// them into a maya Element. No widget owns mutable state, reads a global, or
// paints a literal colour: props in, tree out. State lives in the program's
// model; widgets are the pure projection of it.
//
// Deriving from `widget` (a stateless mixin using deducing-this) makes any
// widget a maya DSL Node — so it drops straight into v(...)/h(...) and takes
// the runtime pipes (| grow(1), | width(n), ...).

#include <concepts>
#include <functional>

#include <maya/element/builder.hpp>
#include <maya/element/element.hpp>

#include <eemacs/tui/core/geometry.hpp>

namespace eemacs::tui {

using maya::Element;

template <class W>
concept Widget = std::copy_constructible<W> && requires(const W& w) {
    { w.view() } -> std::same_as<Element>;
};

/// Widgets that know their size before layout — the only kind that can
/// float (popups clamp and flip against their exact extent).
template <class W>
concept SizedWidget = Widget<W> && requires(const W& w) {
    { w.extent() } -> std::same_as<Extent>;
};

struct widget {
    template <class Self>
    [[nodiscard]] Element build(this const Self& self) {
        static_assert(Widget<Self>, "a widget needs `Element view() const`");
        return self.view();
    }
    template <class Self>
    [[nodiscard]] operator Element(this const Self& self) { return self.view(); }
};

/// A size-dependent leaf: `render(w, h)` runs at paint time with the cells
/// layout gave it. Its MEASURE is explicit (`rows` tall, as wide as offered)
/// — maya's auto-measure would otherwise call render() at an unbounded
/// height to discover one, which for a text area means building ~10⁶ rows.
/// `rows == 0` means "no intrinsic height; grow into the parent".
[[nodiscard]] inline Element sized(std::function<Element(int, int)> render, int rows = 0) {
    auto b = maya::detail::component(std::move(render));
    b.measure([rows](int max_w) {
        return maya::Size{maya::Columns{max_w}, maya::Rows{rows > 0 ? rows : 1}};
    });
    if (rows > 0) b.height(maya::Dimension::fixed(rows));
    else          b.grow(1.f);
    return std::move(b).build();
}

} // namespace eemacs::tui
