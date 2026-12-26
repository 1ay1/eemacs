#pragma once
// Frame › WindowTree › Window › TextArea › ScrollBar
//
// An overlay-style scroll bar: no track, a slim rounded thumb that brightens
// when the pointer is over the bar, and an overview ruler of ticks —
// diagnostics in their severity colour, search hits in the match colour —
// so you can see where things are in the file. Geometry is read from the
// window's ScrollState, which layout measures.
//
// Mouse: `target::ScrollBar` — press jumps, drag scrolls (thumb_offset()).

#include <eemacs/gui/core/look.hpp>
#include <eemacs/gui/core/widget.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/props.hpp>

namespace eemacs::gui {

struct ScrollBar {
    WindowId                       window{};
    Look                           look{};
    int                            total_lines = 0;
    double                         progress = 0;    // 0..1 through the file (LineScroll::progress)
    const std::vector<Diagnostic>* diagnostics = nullptr;
    const Overlays*                decorations = nullptr;
    const std::vector<FringeAt>*   changes = nullptr;   // lines that differ from the last commit
    float                          height_px = 0;   // the view's height

    static constexpr float kWidth = 12.0f;

    [[nodiscard]] Node view(const Ctx& c) const;

    /// Where through the file (0..1) the thumb's centre at bar-local `y` is.
    [[nodiscard]] double progress_for(float y) const noexcept;
    /// Lines that fit in the view.
    [[nodiscard]] double rows() const noexcept;
};

} // namespace eemacs::gui
