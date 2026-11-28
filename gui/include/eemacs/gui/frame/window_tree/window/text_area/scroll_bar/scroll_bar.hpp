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

#include "../../../../../core/look.hpp"
#include "../../../../../core/widget.hpp"
#include "../props.hpp"

namespace eemacs::gui {

struct ScrollBar {
    WindowId                       window{};
    Look                           look{};
    const mayag::ScrollState*      scroll = nullptr;
    int                            total_lines = 0;
    const std::vector<Diagnostic>* diagnostics = nullptr;
    const std::vector<Decoration>* decorations = nullptr;
    float                          height_px = 0;   // fallback before layout measured

    static constexpr float kWidth = 12.0f;

    [[nodiscard]] Node view(const Ctx& c) const;

    /// The scroll offset that puts the thumb's centre at bar-local `y`.
    [[nodiscard]] static float offset_for(const mayag::ScrollState& s, float y) noexcept;
};

} // namespace eemacs::gui
