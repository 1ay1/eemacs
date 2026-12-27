#include <eemacs/gui/core/look.hpp>

#include <algorithm>
#include <cmath>

namespace eemacs::gui {

namespace {
float g_corner_scale = 1.0f;
}

float corner(float r) noexcept { return g_corner_scale <= 0.0f ? std::min(r, 1.5f) : r * g_corner_scale; }
void set_corner_scale(float s) noexcept { g_corner_scale = s; }

float Look::sp(float px) const noexcept { return std::round(px * room); }

float Look::advance(const Ctx& c, std::string_view s, float size, bool mono) const {
    mayag::TextStyle st;
    st.size = size;
    if (mono) {
        st.family = mayag::FontFamily::mono;
        st.ligatures = false;
    }
    return c.measurer().advance(s, st);
}

Look Look::of(const Ctx& c, const EmacsTheme& t, const Prefs& p) {
    Look l;
    l.theme = &t;
    // corners: square, the theme's own, or rounder
    const float round = p.corners <= 0 ? 0.0f : p.corners == 1 ? 1.0f : 1.8f;
    set_corner_scale(round);
    l.radius = p.corners <= 0 ? 1.5f : (t.chrome.radius_small + 1.0f) * round;
    l.radius_lg = p.corners <= 0 ? 2.0f : (t.chrome.radius_medium + 1.0f) * round;
    // the interface size scales the chrome with it, so bars keep their
    // proportions; Density then gives every bar and row less or more room
    constexpr float kRoom[] = {0.86f, 1.0f, 1.16f};
    l.room = kRoom[std::clamp(p.density, 0, 2)];
    const float k = p.ui / 13.0f * l.room;
    l.ui = p.ui;
    l.ui_small = std::round(p.ui * (11.5f / 13.0f) * 2.0f) / 2.0f;
    l.menu_h = std::round(30.0f * k);
    l.tab_h = std::round(34.0f * k);
    l.header_h = std::round(26.0f * k);
    l.mode_h = std::round(28.0f * k);
    l.echo_h = std::round(30.0f * k);
    l.row_h = std::round(28.0f * k);
    l.tree_row = std::round(24.0f * k);
    l.control_h = std::round(26.0f * k);
    l.pad = std::round(10.0f * l.room);
    l.gap = std::round(6.0f * l.room);
    l.tree_indent = p.tree_indent;
    l.tab_icons = p.tab_icons;
    l.tab_close = p.tab_close;
    l.tree_icons = p.tree_icons;
    l.tree_git = p.tree_git;
    l.backdrop = p.backdrop;
    l.palette_centred = p.palette_centred;
    l.ligatures = p.ligatures;
    l.inactive_code = p.fade_unused ? 0.5f : 1.0f;
    l.selection_ws = p.selection_ws;
    l.sticky_rows = p.sticky ? 5 : 0;
    l.minimap = p.minimap;
    l.code = p.code;
    const float w = l.advance(c, "0000000000", l.code, true) / 10.0f;
    l.cell_w = w > 0.0f ? w : l.code * 0.6f;
    l.line_h = std::round(l.code * p.spacing);
    l.caret = p.caret;
    l.blink = p.blink;
    l.blink_smooth = p.blink_smooth;
    l.shadows = p.shadows;
    l.sidebar_w = p.sidebar_w;
    l.sidebar_right = p.sidebar_right;
    return l;
}

} // namespace eemacs::gui
