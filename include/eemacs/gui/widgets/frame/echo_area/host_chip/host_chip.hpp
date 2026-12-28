#pragma once
// Frame › EchoArea › HostChip
//
// The computer the project is on, at the very left of the bottom bar, when it
// is not this one: its name, and whether it is there. A click (`Act{Do::host,
// 0}`) opens what can be done about it.

#include <cstdint>
#include <string>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

enum class HostState : std::uint8_t { up, connecting, lost };

struct HostChip {
    Look        look{};
    std::string name;    ///< "me@box"
    HostState   state = HostState::up;

    [[nodiscard]] Node view(const Ctx& c) const;
    /// How wide it is.
    [[nodiscard]] float width(const Ctx& c) const;
};

} // namespace eemacs::gui
