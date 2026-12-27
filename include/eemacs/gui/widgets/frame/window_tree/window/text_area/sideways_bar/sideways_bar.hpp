#pragma once
// frame › window_tree › window › text_area › SidewaysBar
//
// The bar along the bottom of the text when a line on screen runs past its
// right edge: where the view is across the longest line, and a handle to
// drag it by (target::SideBar).

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct SidewaysBar {
    WindowId window{};
    float    width = 0;      ///< the text area's
    float    top = 0;        ///< where the bar goes, down the text area
    float    thumb_x = 0, thumb_w = 0;

    static constexpr float kHeight = 12.0f;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
