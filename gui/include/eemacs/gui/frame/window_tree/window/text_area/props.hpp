#pragma once
// Frame › WindowTree › Window › TextArea — what the text area is told.
//
// Measurement cells: mayag writes layout facts (a scroll viewport's size,
// a split's rect) into state the PROGRAM owns. The model holds them behind
// shared_ptr, so the props copied into the widget tree point at the same
// cell the program reads in update(). That is mayag's ScrollState idiom,
// carried through value-typed props.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <mayag/mayag.hpp>

#include <eemacs/core/line_scroll.hpp>
#include <eemacs/core/overlay.hpp>
#include <eemacs/core/engine_view.hpp>

#include "../../../../core/geometry.hpp"
#include "../../../../core/text.hpp"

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

/// What part of which text, and where point and mark are.
struct Viewport {
    std::shared_ptr<const Text> text = std::make_shared<const Text>();
    /// A code view's position: first line + pixels of it scrolled away (Emacs's
    /// window-start + vscroll). Never an absolute pixel offset, so positions
    /// stay exact in a file of any length.
    eemacs::core::LineScroll    pos{};
    int                         scrolled = 0;   // WindowView::scrolled as last shown
    /// For a code view, only a measurement cell (layout writes the viewport
    /// size into it; its offset stays 0). A page scrolls by it in pixels.
    ScrollCell                  scroll = std::make_shared<mayag::ScrollState>();
    Pos                         point{};
    std::optional<Pos>          mark{};       // set ⇒ region active
    Overlays                    decorations;
    std::vector<Diagnostic>     diagnostics;
    /// A quiet note at the end of one line (inline git blame); a problem's
    /// message on that line wins the space.
    struct LineNote { int line = 0; std::string text; };
    std::optional<LineNote>     line_note;
    std::vector<FringeAt>       fringe;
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
struct Display {
    LineNumbers        numbers = LineNumbers::absolute;
    bool               hl_line = true;
    std::optional<int> fill_column = 80;
    bool               indent_guides = true;
    bool               trailing_whitespace = true;
    bool               scroll_bar = true;
    bool               sideline = true;   // inline diagnostic messages
    bool               cursor = true;     // a hollow cursor when not selected (cursor-in-non-selected-windows)
};

} // namespace eemacs::gui
