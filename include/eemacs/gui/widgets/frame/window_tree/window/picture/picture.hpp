#pragma once
// Window › Picture
//
// A picture's file, shown as one: in the middle of its pane, whole when it is
// larger than that, over a checkerboard where it is see-through. A small bar
// floating at the bottom goes to those beside it, turns it, zooms it. Zoomed
// past the pane's edges it scrolls both ways (the wheel, a drag).
//
// Targets: `TextArea{window}` (the pane), `PaneAct{window, Do::pic_*}`, `PictureAt{window, index}`.

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <mayag/mayag.hpp>

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

namespace eemacs::gui {

/// The board under a see-through picture: squares of two quiet shades.
struct Checkers {
    Look        look{};
    mayag::Vec2 size{};

    [[nodiscard]] Node view(const Ctx& c) const;
};

struct Picture {
    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<mayag::ScrollState> scroll;
    std::shared_ptr<DocState>           doc;      // its texture and how far it is zoomed
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;
    /// How large it is shown when nobody zoomed it: whole, and no larger than
    /// it is (a drawing, which has no pixels, may grow).
    [[nodiscard]] static float fit(const DocState& d, mayag::Vec2 pane) noexcept;
    /// How large it is shown now.
    [[nodiscard]] static float scale(const DocState& d, mayag::Vec2 pane) noexcept { return d.zoom > 0 ? d.zoom : fit(d, pane); }
    /// As large as leaves nothing of the pane empty.
    [[nodiscard]] static float fill(const DocState& d, mayag::Vec2 pane) noexcept;
    /// Where its corner is in what scrolls.
    [[nodiscard]] static mayag::Vec2 origin(const DocState& d, mayag::Vec2 pane) noexcept;
    /// Why there is nothing to see, in a sentence.
    [[nodiscard]] static std::string trouble(const DocState& d);
    static constexpr double kSaid = 1.4;   // seconds what a key did is shown
    static constexpr double kStill = 2;    // and those after which a pointer that lies still is hidden, on the whole screen
    /// Seconds, by a clock that is the same while something is drawn and while something happens.
    [[nodiscard]] static double clock() noexcept;

    // its folder at a glance: rows of cells, only those near the ones in sight are there
    static constexpr float kCellW = 184, kCellH = 200;
    [[nodiscard]] static int across(mayag::Vec2 pane) noexcept;
    [[nodiscard]] static mayag::Vec2 cell_at(const PictureGrid& g, mayag::Vec2 pane, int i) noexcept;
    [[nodiscard]] static std::pair<int, int> in_sight(const PictureGrid& g, mayag::Vec2 pane) noexcept;
    /// The next step up or down from `at`.
    [[nodiscard]] static float step(float at, int by) noexcept;
};

/// All the pictures of a folder, small, in rows.
struct PictureGlance {
    WindowId                            window{};
    Look                                look{};
    std::shared_ptr<mayag::ScrollState> scroll;
    std::shared_ptr<PictureGrid>        grid;
    bool                                active = true;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
