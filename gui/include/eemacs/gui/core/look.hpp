#pragma once
// eemacs::gui — Look: the frame's metrics, measured once per frame.
//
// Every surface agrees on these: the code font's cell width (measured from
// the REAL monospace face, so carets and selections land on glyph edges),
// the line height, the UI type scale, bar heights and radii. The Frame
// builds one Look from the Ctx and passes it down; nothing guesses
// `font_size * 0.6`.

#include <string_view>

#include "../face/face.hpp"
#include "widget.hpp"

namespace eemacs::gui {

/// A fixed corner radius as the Corners setting shapes it (square: almost
/// none, round: larger). The Frame sets the scale each frame, before any
/// widget builds; every widget writes `radius(corner(6))`, never `radius(6)`.
[[nodiscard]] float corner(float r) noexcept;
void set_corner_scale(float s) noexcept;

struct Look {
    const EmacsTheme* theme = nullptr;

    /// Speak plainly: tooltips and labels say "Click to save", not
    /// "mouse-1: save-buffer". Set by the Frame for beginners.
    bool plain = false;

    // type
    float ui       = 13.0f;   // chrome labels
    float ui_small = 11.5f;   // annotations, key hints, counts
    float code     = 14.0f;   // buffer text (monospace)
    float line_h   = 21.0f;   // buffer line height
    float cell_w   = 8.4f;    // monospace advance, measured

    // chrome
    float menu_h   = 30.0f;
    float tab_h    = 34.0f;   // tab bar / tab line
    float header_h = 26.0f;
    float mode_h   = 28.0f;
    float echo_h   = 30.0f;
    float row_h    = 28.0f;   // list rows in popups / completions
    float radius   = 7.0f;
    float radius_lg = 11.0f;

    // the user's appearance settings (Settings › Appearance)
    enum class Caret : unsigned char { block, bar, underline, none };
    Caret caret      = Caret::block;
    bool  shadows    = true;
    float sidebar_w  = 224.0f;

    /// What the Settings page asks for: type sizes, line spacing (a factor of
    /// the code size) and corner rounding (0 square, 1 the theme's, 2 rounder).
    struct Prefs {
        float ui = 13.0f, code = 14.0f, spacing = 1.55f;
        int   corners = 1;
        Caret caret = Caret::block;
        bool  shadows = true;
        float sidebar_w = 224.0f;
    };

    /// Measure the font metrics against the frame's text engine.
    [[nodiscard]] static Look of(const Ctx& c, const EmacsTheme& t, const Prefs& p);
    [[nodiscard]] static Look of(const Ctx& c, const EmacsTheme& t) { return of(c, t, Prefs{}); }

    /// Advance of `s` in the UI or code face.
    [[nodiscard]] float advance(const Ctx& c, std::string_view s, float size, bool mono = false) const;
};

} // namespace eemacs::gui
