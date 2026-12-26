#pragma once
// eemacs::tui — chip: the atom of every bar (tabs, crumbs, mode-line
// segments, menu titles, list rows).
//
// A chip is a styled run that (1) never flex-shrinks — when a bar runs out
// of room it clips at the edge instead of squeezing labels into each other
// — and (2) optionally registers a mouse target over exactly the cells it
// paints.

#include <optional>

#include <eemacs/tui/input/target.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/core/widget.hpp>

namespace eemacs::tui {

[[nodiscard]] Element chip(Runs r, std::optional<Target> t = std::nullopt);
[[nodiscard]] Element chip(Element e, std::optional<Target> t = std::nullopt);

} // namespace eemacs::tui
