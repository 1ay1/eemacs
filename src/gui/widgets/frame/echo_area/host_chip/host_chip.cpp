#include <eemacs/gui/widgets/frame/echo_area/host_chip/host_chip.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>

namespace eemacs::gui {

namespace {

[[nodiscard]] std::string said(const HostChip& h) {
    switch (h.state) {
    case HostState::connecting: return h.name + ", reconnecting\u2026";
    case HostState::lost: return h.name + ", not connected";
    case HostState::up: break;
    }
    return h.name;
}

} // namespace

float HostChip::width(const Ctx& c) const { return look.advance(c, said(*this), look.ui_small) + 13.0f + 5.0f + 2.0f * Chip{}.pad_x; }

Node HostChip::view(const Ctx& c) const {
    const auto ink = state == HostState::up ? face::fg_success : state == HostState::connecting ? face::fg_warning : face::fg_error;
    const char* tip = state == HostState::up ? "This project is on another computer \u2014 click for its folders, ports, Disconnect"
                    : state == HostState::connecting ? "The connection dropped: it is being made again" : "Click to connect again";
    return Chip{.look = look, .target = target::Act{Do::host, 0}, .tip = tip, .height = look.echo_h - 8}.view(
        c, IconText{.look = look, .icon = mayag::dsl::Icon::server, .text = said(*this), .icon_ink = ink}.view(c));
}

} // namespace eemacs::gui
