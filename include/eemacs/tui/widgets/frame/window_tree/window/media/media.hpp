#pragma once
// Frame › WindowTree › Window › MediaView
//
// A film or a song in the terminal: the film's frames as pictures, a song's
// cover and whose it is; under them the time line and a row that says where it
// is and which keys do what. A press on the time line goes there.

#include <memory>
#include <string>

#include <eemacs/media/player.hpp>
#include <eemacs/tui/core/pictures.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/pointer.hpp>

namespace eemacs::tui {

struct MediaState {
    std::string                            file, name;
    std::unique_ptr<eemacs::media::Player> player;
    Pictures::Ready                        shown{};   // the frame on screen
    PictureBox                             box{};
    std::string                            said;      // what a key just did, until the next one
    int                                    width = 0, height = 0;   // as last drawn
    bool                                   reads = false;           // subtitles are text here, not part of the picture
    bool                                   drawn = false;           // since the last snapshot
};

struct MediaView : widget {
    WindowId                    window{};
    std::shared_ptr<MediaState> state;

    [[nodiscard]] Element view() const;

private:
    [[nodiscard]] Element render(int w, int h) const;
};

} // namespace eemacs::tui
