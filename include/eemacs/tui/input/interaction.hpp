#pragma once
// eemacs::tui — Interaction: what the pointer is doing, as widgets see it.
//
// Widgets are pure functions of their props, so hover and press state is a
// prop like any other. The program derives an Interaction from its Pointer
// each frame and the Frame hands it down the tree; a widget asks
// `ix.hot(target::Tab{i})` to decide whether to light up.

#include <optional>

#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

struct Interaction {
    std::optional<Target> hover;   // under the pointer
    std::optional<Target> held;    // captured by a press (drag in progress)

    [[nodiscard]] constexpr bool hot(const Target& t) const noexcept {
        return (hover && same(*hover, t)) || held_on(t);
    }
    [[nodiscard]] constexpr bool held_on(const Target& t) const noexcept {
        return held && same(*held, t);
    }
    /// Any target of alternative T is hot (e.g. "some candidate is hovered").
    template <class T>
    [[nodiscard]] constexpr std::optional<T> hovering() const noexcept {
        if (hover) if (const auto* p = std::get_if<T>(&*hover)) return *p;
        return std::nullopt;
    }
};

} // namespace eemacs::tui
