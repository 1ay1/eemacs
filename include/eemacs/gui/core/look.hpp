#pragma once
// eemacs::gui — Look: the frame's metrics, measured once per frame.
//
// Every surface agrees on these: the code font's cell width (measured from
// the REAL monospace face, so carets and selections land on glyph edges),
// the line height, the UI type scale, bar heights and radii. The Frame
// builds one Look from the Ctx and passes it down; nothing guesses
// `font_size * 0.6`.

#include <string_view>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/core/widget.hpp>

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
    bool  blink      = false;   // the caret blinks for a while after it moves
    bool  blink_smooth = false; // fading out and in, not off and on
    double typed     = 0;       // when a key or a press last came (the view's clock): a field's caret blinks from there
    bool  shadows    = true;
    float sidebar_w  = 224.0f;
    bool  sidebar_right = false;   // the project panel is on the right of the windows

    // ── design tokens: every widget sizes itself from these, never from a
    // literal, so Density (and the interface size) reshape the whole window ──
    float room      = 1.0f;    // Density: 0.86 compact, 1 comfortable, 1.16 spacious
    float tree_row  = 24.0f;   // a row of the project panel and the side panels
    float tree_indent = 12.0f; // a level of the tree
    float control_h = 26.0f;   // a button, a field
    float pad       = 10.0f;   // a bar's or a row's inner padding
    float gap       = 6.0f;    // between an icon and its label
    /// `px` at the chosen density, on a whole pixel: `l.sp(8)`.
    [[nodiscard]] float sp(float px) const noexcept;

    // what the chrome shows (Settings › Window)
    enum class TabClose : unsigned char { on_hover, always, never };
    bool     tab_icons  = true;
    TabClose tab_close  = TabClose::on_hover;
    bool     tree_icons = true;
    bool     tree_git   = true;
    bool     backdrop   = true;    // dim the window behind the palette and dialogs
    bool     palette_centred = false;
    bool     ligatures  = false;   // code is shaped with the font's ligatures (!= as one sign)
    float    inactive_code = 0.5f; // how much of its colour unused code keeps (1: all of it)
    bool     selection_ws = true;  // spaces and tabs in a selection are shown
    int      sticky_rows = 5;      // scope lines pinned at the top of code at most (0: none)
    bool     minimap = false;      // the file in miniature beside its text

    /// What the Settings page asks for: type sizes, line spacing (a factor of
    /// the code size) and corner rounding (0 square, 1 the theme's, 2 rounder).
    struct Prefs {
        float ui = 13.0f, code = 14.0f, spacing = 1.55f;
        int   corners = 1;
        Caret caret = Caret::block;
        bool  blink = false, blink_smooth = false;
        double typed = 0;
        bool  shadows = true;
        float sidebar_w = 224.0f;
        bool  sidebar_right = false;
        int      density = 1;   // compact / comfortable / spacious
        bool     tab_icons = true;
        TabClose tab_close = TabClose::on_hover;
        bool     tree_icons = true, tree_git = true;
        float    tree_indent = 12.0f;
        bool     backdrop = true, palette_centred = false;
        bool     ligatures = false;
        bool     fade_unused = true, selection_ws = true;
        bool     sticky = true;
        bool     minimap = false;
    };

    /// Measure the font metrics against the frame's text engine.
    [[nodiscard]] static Look of(const Ctx& c, const EmacsTheme& t, const Prefs& p);
    [[nodiscard]] static Look of(const Ctx& c, const EmacsTheme& t) { return of(c, t, Prefs{}); }

    /// How lit a caret is that last moved at `since` (1: steady, or lit; 0: the
    /// dark half of a blink), asking for the frame where that changes.
    [[nodiscard]] float caret_glow(const Ctx& c, double since) const;

    /// Advance of `s` in the UI or code face.
    [[nodiscard]] float advance(const Ctx& c, std::string_view s, float size, bool mono = false) const;
};

} // namespace eemacs::gui
