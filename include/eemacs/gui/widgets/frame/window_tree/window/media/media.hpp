#pragma once
// Window › Media
//
// A film or a song. A film fills its pane, and its bar steps aside while it
// plays and the pointer rests; a song shows its cover, whose it is and the
// line being sung. The bar is the same for both: the time line, play and the
// files beside this one, how loud, and at the right subtitles, speed, the rest
// and the whole screen.
//
// Targets: `TextArea{window}` (the pane), `PaneAct{window, Do::media_*}`,
// `MediaPart{window, 0 | 1}`: the time line and the loudness, held and dragged.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <mayag/mayag.hpp>

#include <eemacs/media/player.hpp>
#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

/// What a pane shows of a player; the program moves it.
struct MediaState {
    std::string                             file, name;
    std::shared_ptr<const eemacs::media::Now> now = std::make_shared<const eemacs::media::Now>();
    std::uint32_t                           picture = 0;      // the texture its frames are put in; 0: none came yet
    std::uint32_t                           peek = 0;         // that of the frame under the pointer on the time line
    mayag::Vec2                             peek_size{};
    bool                                    peek_ready = false;   // that frame is of the moment pointed at, not of another
    std::vector<float>                      wave;             // how loud the song is along its length, 0 to 1
    std::string                             before, after;    // the files beside it in its folder
    std::optional<mayag::Vec2>              pressed;          // where the button went down on the picture
    std::optional<mayag::Vec2>              over;             // where the pointer is in the pane
    double                                  moved = -10;      // when it last moved (Media::clock)
    double                                  click_due = -1;   // a click that may yet be the first of two
    std::string                             said;             // what a key just did, for a moment
    double                                  said_at = -10;
    bool                                    left = false;     // the time that is left, not the whole length
    bool                                    whole = false;    // it has the whole screen
    bool                                    fill = false;     // no part of the pane is left empty: the film's edges are cut
    enum class Panel : std::uint8_t { none, words, sound, film, play } panel = Panel::none;
    /// A row of the panel (media_panel.hpp).
    struct Row {
        enum class Kind : std::uint8_t { heading, choice, flag, step, inks, act } kind{};
        std::string                label, value, less, more;   // less, more: what the two buttons beside a value do
        bool                       on = false, can = true;     // on: chosen; of a value: not what it is by itself
        std::vector<std::uint32_t> inks{};                     // 0xRRGGBB
        int                        ink = -1;
    };
    std::vector<Row>                        rows;
    int                                     panel_top = 0;    // the first of them seen
    enum class Hold : std::uint8_t { none, line, loud } hold = Hold::none;
    double                                  held = 0, was = 0;   // where the time line is held, in seconds; how loud it was
};

struct Media {
    static constexpr float  kBarH = 78, kPad = 14, kLineH = 38, kMargin = 12, kLoudW = 72;
    static constexpr double kRest = 2.2, kSaid = 0.9;   // seconds until the bar steps aside, and a word goes

    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<mayag::ScrollState> scroll;   // only measures the pane
    std::shared_ptr<MediaState>         state;
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;

    /// Seconds, for `moved` and the like. (Ctx::time is only there while a frame is made.)
    [[nodiscard]] static double clock() noexcept;
    /// How much larger the bar is on the whole screen: it is looked at from further away.
    [[nodiscard]] static float larger(bool whole, mayag::Vec2 pane) noexcept;
    /// Where the bar and its time line are in a pane this large.
    [[nodiscard]] static mayag::Rect bar(mayag::Vec2 pane, bool whole) noexcept;
    [[nodiscard]] static mayag::Rect line(mayag::Vec2 pane, bool whole) noexcept;
    /// The size of the film's frames in it: whole, and no part of the pane it could have is left.
    [[nodiscard]] static mayag::Vec2 fit(const eemacs::media::Now& n, mayag::Vec2 pane, bool fill = false) noexcept;
    /// The moment the time line is held at, or that is under the pointer, if it is on it.
    [[nodiscard]] static std::optional<double> moment(const MediaState& s, mayag::Vec2 pane) noexcept;
    [[nodiscard]] static bool bar_shown(const MediaState& s, mayag::Vec2 pane, double time) noexcept;
};

} // namespace eemacs::gui
