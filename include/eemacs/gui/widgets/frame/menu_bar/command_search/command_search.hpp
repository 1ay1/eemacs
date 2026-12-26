#pragma once
// Frame › MenuBar › CommandSearch
//
// The search box in the middle of the menu bar: a click opens the command
// palette. It says so with a magnifier, a hint and the palette's shortcut as
// a key cap, and its edge warms to the accent under the pointer.
// `CommandSearch{}`.

#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct CommandSearch {
    Look        look{};
    std::string hint = "Search commands";
    std::string keys = "M-x";
    float       width = 340;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
