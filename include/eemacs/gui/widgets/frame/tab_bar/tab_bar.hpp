#pragma once
// Frame › TabBar
//
// tab-bar-mode: frame tabs (window configurations) as pills, numbered like
// tab-bar-tab-hints, with a close button that appears on hover and a "+".
// Targets: `Tab{i}`, `TabClose{i}`, `TabNew{}`.

#include <string>
#include <vector>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct TabBar {
    Look                     look{};
    std::vector<std::string> tabs;
    int                      current = 0;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
