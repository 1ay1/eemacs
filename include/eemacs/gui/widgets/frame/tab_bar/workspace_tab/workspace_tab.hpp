#pragma once
// Frame › TabBar › WorkspaceTab
//
// One workspace: its number, its name, and a × that shows under the pointer.
// The current one is a raised pill. `Tab{index}`; its × is `TabClose{index}`.

#include <cstdint>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct WorkspaceTab {
    Look         look{};
    std::uint8_t index = 0;
    std::string  name;
    bool         current = false;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
