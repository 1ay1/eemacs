#pragma once
// Frame › WindowTree › Window › PictureView
//
// A picture's file as the picture, in the middle of the pane and no larger
// than it, with a quiet line under it: what it is, its size, its file's. One
// that moves plays; Space pauses it.

#include <memory>
#include <string>

#include <eemacs/tui/core/pictures.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/pointer.hpp>

namespace eemacs::tui {

/// The picture as last drawn: held for as long as the window shows it, so the terminal keeps it.
struct PictureState {
    std::string     file;
    Pictures::Ready shown{};
    PictureBox      box{};
    std::unique_ptr<Pictures::Player> player{};   // it may move: null when it can't
    std::int64_t                      played = -1;   // the version of the file the player has
};

struct PictureView : widget {
    WindowId                      window{};
    std::shared_ptr<PictureState> state;

    [[nodiscard]] Element view() const;

private:
    [[nodiscard]] Element render(int w, int h) const;
};

} // namespace eemacs::tui
