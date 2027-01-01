#pragma once
// Window › Media › TimeLine
//
// How far a film or a song is: a line with a gap at each chapter, or the
// song's own loudness. What was played is filled, the part played over and
// over is marked, and the moment under the pointer has a mark of its own.

#include <optional>

#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>

namespace eemacs::gui {

struct TimeLine {
    WindowId              window{};
    Look                  look{};
    const MediaState*     state = nullptr;
    mayag::Vec2           size{};
    std::optional<double> under;   // the moment the pointer is on

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
