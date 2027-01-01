#pragma once
// Frame › WindowTree › Window › TextArea — what the text area is told.
//
// Measurement cells: mayag writes layout facts (a scroll viewport's size,
// a split's rect) into state the PROGRAM owns. The model holds them behind
// shared_ptr, so the props copied into the widget tree point at the same
// cell the program reads in update(). That is mayag's ScrollState idiom,
// carried through value-typed props.

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <mayag/mayag.hpp>

#include <eemacs/core/line_scroll.hpp>
#include <eemacs/core/overlay.hpp>
#include <eemacs/core/engine_view.hpp>

#include <eemacs/gui/core/doc_page.hpp>
#include <eemacs/gui/core/geometry.hpp>
#include <eemacs/gui/core/text.hpp>

namespace eemacs::gui {

using ScrollCell = std::shared_ptr<mayag::ScrollState>;

enum class LineNumbers : std::uint8_t { off, absolute, relative };
enum class Severity : std::uint8_t { note, warning, error };

/// Gutter marks: version control and breakpoints. Diagnostics carry their own.
enum class FringeMark : std::uint8_t { added, modified, removed, breakpoint };
struct FringeAt {
    int        line = 0;
    FringeMark mark = FringeMark::modified;
};

/// flymake / eglot diagnostic: underlined, dotted in the gutter, its message
/// shown inline at the end of the line (sideline), ticked on the scroll bar.
struct Diagnostic {
    Range       range;
    Severity    severity = Severity::error;
    std::string message;
};

/// Search matches, the current match, the matching paren: core's overlay
/// index, shared by the buffer, its windows and its undo steps (copying it
/// is one pointer); a row asks it for that one line.
using Overlays = eemacs::core::Overlays;
using OverlayKind = eemacs::core::OverlayKind;

/// A folder's pictures at a glance, in the place of the one looked at.
struct PictureGrid {
    std::string                                     folder;
    std::shared_ptr<const std::vector<std::string>> names;
    int                                             at = 0;      // the one Enter opens
    std::map<int, std::uint32_t>                    thumbs;      // the textures of those in sight, 0: it can't be shown
    std::shared_ptr<mayag::ScrollState>             scroll = std::make_shared<mayag::ScrollState>();
};

/// A rendered document's own state (a Markdown preview): what its text says,
/// that set for the pane's width, its pictures, what is selected, and where
/// the view is on its way to. Shared by copies of the window.
struct DocState {
    const Text*                       of = nullptr;   // the text `pictures` were read from
    DocPictures     pictures;         // by what the text calls them
    int             pictured = 0;     // counts what came of them: the page is set again
    std::uint64_t   inked = 0;        // the colours and size its formulas and diagrams were drawn in
    std::shared_ptr<const std::vector<eemacs::core::markdown::Block>> blocks;
    std::shared_ptr<const DocPage> page;
    std::uint64_t   page_key = 0;
    std::set<int>   folds;            // those that are not as they were written
    std::uint32_t   from = 0, to = 0; // what is selected of the page's words
    std::string     find;             // what Find looks for: marked on the page
    int             find_line = -1;   // and the line of the text it is at
    std::optional<mayag::Vec2> press, drag;   // where the pointer went down on the page, and is: the next frame knows the letters there
    double          want = -1;        // a line of the text to bring to the top; its fraction, how far on to the next block
    double          goal = -1;        // the offset to go to
    bool            to_end = false;
    int             followed = -1;    // the top line of the text's own pane, as last followed
    // a picture's file (picture.hpp)
    std::string     file;
    std::int64_t    written = 0;      // when, and how large it is
    std::uint64_t   bytes = 0;
    mayag::Vec2     natural{};        // the picture's own size
    bool            drawing = false;  // an SVG: sharp at any size
    std::string     format;           // "PNG"; empty when it isn't known
    std::uint64_t   film = 0;         // names it when its format can move
    std::optional<bool> playing;      // it does move: is it now?
    float           zoom = 0;         // 0: whole, in the pane
    int             way = 1;          // how it was turned here (pictures::way_up)
    std::uint64_t   key = 0;          // of its textures
    bool            away = false;     // a copy of what is on another machine: nothing is beside it
    bool            looked = false;   // its folder was asked for
    int             place = 1, among = 1;   // it is this one of so many there
    bool            info = false;     // the panel is open
    std::shared_ptr<const std::vector<std::pair<std::string, std::string>>> about;   // what it says
    std::uint64_t   described = 0;    // (of which of its textures that was asked)
    std::string     said;             // what a key did, for a moment
    double          said_at = -100;   // (Picture::clock)
    bool            whole = false;    // it has the whole screen
    double          moved = -100;     // when the pointer last did there
    std::uint8_t    ground = 0;       // what is under it: a board, something dark, something light
    std::optional<bool> slides;       // a slideshow: does it go on by itself?
    struct Sharp { std::uint32_t handle = 0; mayag::Rect of{}; };
    std::optional<Sharp> sharp;       // zoomed far in: this part of it again, its pixels as squares
    std::string     pixel;            // the colour under the pointer
    std::shared_ptr<PictureGrid> grid;
    bool            resting = false, full = false;   // looked at for longer than a moment: all of its pixels are worth reading
    struct Before { std::uint32_t handle = 0; mayag::Vec2 natural{}; std::uint64_t key = 0; int w = 0, h = 0; bool same = false; };
    std::optional<Before> before;     // what was here, shown until this one can be

    /// This comes in the place of `was` (itself, turned).
    void follow(const DocState& was) {
        std::optional<Before> last = was.before;
        float most = 0;
        for (const auto& [name, p] : was.pictures)
            if (p.handle != 0 && p.w > most) most = p.w, last = Before{p.handle, was.natural, was.key, static_cast<int>(p.w), static_cast<int>(p.h)};
        before = last;
        if (before) before->same = this == &was;
        about = was.about;
        moved = was.moved;
    }
};

/// What part of which text, and where point and mark are.
struct Viewport {
    std::shared_ptr<const Text> text = std::make_shared<const Text>();
    /// A code view's position: first line + pixels of it scrolled away (Emacs's
    /// window-start + vscroll). Never an absolute pixel offset, so positions
    /// stay exact in a file of any length.
    eemacs::core::LineScroll    pos{};
    int                         scrolled = 0;   // WindowView::scrolled as last shown
    float                       left = 0;       // px of the lines scrolled away to the left
    /// Where the caret was last drawn and since when (the view's clock): it
    /// blinks from there. Shared by copies.
    struct CaretClock { int line = -1, col = -1; double since = 0; };
    std::shared_ptr<CaretClock> caret_clock = std::make_shared<CaretClock>();
    /// Whether the minimap was drawn last frame. Its room comes out of the
    /// text's, and whether there is room for it is judged by the text's
    /// measured width: without this the two took turns, every frame, in a
    /// pane a little wider than the least that has one. Shared by copies.
    std::shared_ptr<bool>       minimap_shown = std::make_shared<bool>(false);
    bool                        wrap = false;   // long lines continue on the next row (TextArea::shown)
    /// The display map wrapped to the width last asked for, shared by copies.
    struct Wrapped { std::shared_ptr<const eemacs::core::DisplayMap> from, map; int cols = 0, told = 0; };   // told: the width Lisp knows
    std::shared_ptr<Wrapped>    wrapped = std::make_shared<Wrapped>();
    /// For a code view, only a measurement cell (layout writes the viewport
    /// size into it; its offset stays 0). A page scrolls by it in pixels.
    ScrollCell                  scroll = std::make_shared<mayag::ScrollState>();
    std::shared_ptr<DocState>   doc = std::make_shared<DocState>();
    Pos                         point{};
    std::optional<Pos>          mark{};       // set ⇒ region active
    Overlays                    decorations;
    std::vector<Diagnostic>     diagnostics;
    /// A quiet note at the end of one line (inline git blame); a problem's
    /// message on that line wins the space.
    struct LineNote { int line = 0; std::string text; };
    std::optional<LineNote>     line_note;
    /// The completion list is open at the cursor: its line's problem is
    /// about the word being typed, and is underlined but not spelled out.
    bool                        completing = false;
    /// Bracket colours (Settings › Editor): the depth a line begins at, as
    /// Lisp's syntax tables count it. The lines on screen are counted from
    /// there. Unset: brackets are punctuation like any other.
    struct BracketBase { int line = 0, depth = 0; };
    std::optional<BracketBase>  brackets;
    std::vector<FringeAt>       fringe;
    bool                        all_new = false;   // a file git doesn't know: every line is marked added
    std::vector<std::pair<int, bool>> folds;       // lines with a fold arrow, and whether folded
    std::optional<std::vector<std::pair<int, int>>> debug;   // WindowView::debug; nullopt: no breakpoints here
    /// Folds, display strings, overlay strings (Lisp's; null: none).
    std::shared_ptr<const eemacs::core::DisplayMap> display;
    /// mouse-face / help-echo regions (Lisp's), and the one under the
    /// pointer (-1: none). Hovering is decided here, never by Lisp.
    std::vector<eemacs::core::WindowView::HoverRegion> hover;
    int                                                hovered = -1;
    /// Lisp's margin text and fringe bitmaps (flymake, diff-hl, git-gutter).
    std::vector<eemacs::core::WindowView::Mark>        marks;
    /// Lisp's margin areas, in columns (left-margin-width, olivetti): the
    /// left one sits between the gutter and the text, and holds left-margin
    /// marks; the right one narrows the text from the right.
    int left_margin = 0, right_margin = 0;
};

/// Per-window display options (the minor modes that change pixels).
/// Colours written in the text ("#f0883c") get a bar of theirs under them:
/// never, all but a bare "#abc", or that too (a style sheet's).
enum class ColourBars : std::uint8_t { off, some, all };

struct Display {
    LineNumbers        numbers = LineNumbers::absolute;
    bool               hl_line = true;
    std::optional<int> fill_column = 80;
    bool               indent_guides = true;
    bool               trailing_whitespace = true;
    bool               scroll_bar = true;
    bool               sideline = true;   // inline diagnostic messages
    ColourBars         colours = ColourBars::off;
    bool               cursor = true;     // a hollow cursor when not selected (cursor-in-non-selected-windows)
    bool               sticky = false;    // a file of code: the lines that open its blocks pin at the top (StickyLines)
};

} // namespace eemacs::gui
