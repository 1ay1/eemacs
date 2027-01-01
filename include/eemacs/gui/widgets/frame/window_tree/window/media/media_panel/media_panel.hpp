#pragma once
// Window › Media › MediaPanel
//
// Everything about what plays that isn't on the bar, in one place that stays
// open while things are tried: subtitles, sound, the picture, how it plays.
// The program says which rows there are; a row is a choice, a switch, a value
// with less and more beside it, a few colours, or something to do.
//
// Targets: `MediaSet{window, row, op}`; rows 0xFFF0 and up are its tabs.

#include <string>
#include <vector>

#include <eemacs/gui/widgets/frame/window_tree/window/media/media.hpp>

namespace eemacs::gui {

struct MediaPanel {
    static constexpr float         kWidth = 330, kRow = 30, kHead = 42;
    static constexpr int           kMost = 20;   // rows seen at a time: the rest is a turn of the wheel away
    static constexpr std::uint16_t kTabs = 0xFFF0;

    WindowId          window{};
    Look              look{};
    const MediaState* state = nullptr;
    float             larger = 1;   // as the bar is
    mayag::Vec2       extent{};

    [[nodiscard]] Node view(const Ctx& c) const;

    /// Where it is in a pane this large, over the bar.
    [[nodiscard]] static mayag::Rect place(const MediaState& s, mayag::Vec2 pane) noexcept;
    /// How many rows are seen at a time.
    [[nodiscard]] static int fits(const MediaState& s, mayag::Vec2 pane) noexcept;
};

} // namespace eemacs::gui
