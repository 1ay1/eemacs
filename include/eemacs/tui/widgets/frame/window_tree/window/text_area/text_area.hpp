#pragma once
// Frame › WindowTree › Window › TextArea
//
// The body of a window: Gutter │ text │ ScrollBar. Paints a fontified Text
// snapshot from `top`, with hl-line, the active region, overlay faces
// (isearch matches, show-paren, ...), trailing-whitespace, the
// fill-column indicator, truncation marks and the cursor — block in the
// selected window, hollow in the others (cursor-in-non-selected-windows).
//
// It sizes itself to whatever the layout gives it, so it renders through a
// maya component that receives (width, height); the props it captures are
// values (the Text is a shared immutable snapshot), never `this`.
//
// Mouse: the text column is `target::TextArea{window}`; its local cell maps
// to a buffer position with `pos_at`, and `cursor_offset` is the inverse
// (used by the Frame to anchor completion popups at point).

#include <memory>
#include <optional>
#include <vector>

#include <eemacs/core/display.hpp>
#include <eemacs/core/overlay.hpp>

#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/core/widget.hpp>
#include <eemacs/tui/input/interaction.hpp>
#include <eemacs/tui/input/pointer.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/text_area/gutter/gutter.hpp>
#include <eemacs/tui/widgets/frame/window_tree/window/text_area/scroll_bar/scroll_bar.hpp>

namespace eemacs::tui {

/// Search matches, the current match, the matching paren: core's overlay
/// index, shared by the buffer, its windows and its undo steps (copying it
/// is one pointer); a row asks it for that one line.
using Overlays = eemacs::core::Overlays;
using OverlayKind = eemacs::core::OverlayKind;
/// The face an overlay draws in.
[[nodiscard]] Face overlay_face(OverlayKind k) noexcept;

/// flymake / eglot diagnostic: its word underlined in the severity's colour,
/// and (Display::sideline) its message at the end of the line when there's
/// room. The gutter dot and scroll-bar tick come from the fringe and marks.
enum class Severity : std::uint8_t { error, warning, note };
struct Diagnostic {
    Range       range;
    Severity    severity = Severity::error;
    std::string message;
};
/// The face a severity draws in (underline, sideline, card title).
[[nodiscard]] Face severity_face(Severity s) noexcept;

/// What part of which text, and where point and mark are.
struct Viewport {
    std::shared_ptr<const Text> text = std::make_shared<const Text>();
    int                         top = 0;      // first visible line
    int                         scrolled = 0; // WindowView::scrolled as last shown
    int                         hscroll = 0;  // first visible code point
    Pos                         point{};
    std::optional<Pos>          mark{};       // set ⇒ region active
    Overlays                    decorations;
    std::vector<Diagnostic>     diagnostics;
    std::vector<FringeAt>       fringe;
    std::vector<ScrollMark>     scroll_marks;
    /// What Lisp shows differently from the text (folds, display and overlay
    /// strings, line prefixes): core's map, null for none.
    std::shared_ptr<const eemacs::core::DisplayMap> display;
};

/// Per-window display options.
struct Display {
    LineNumbers        numbers = LineNumbers::absolute;
    bool               hl_line = true;
    std::optional<int> fill_column = 80;
    bool               trailing_whitespace = true;
    bool               scroll_bar = true;
    bool               sideline = true;   // inline problems at the end of their line
    /// The cursor's shape (the Settings style, or a buffer's own cursor-type).
    /// Where the keys go it is the terminal's cursor in that shape; any other
    /// (another pane's, a second cursor) is painted: a block as a cell in the
    /// cursor face, a bar or an underline as an underlined cell. None: nothing.
    enum class Caret : std::uint8_t { block, bar, underline, none };
    Caret              caret = Caret::block;
};

struct TextArea : widget {
    WindowId    window{};
    bool        selected = true;
    bool        keys = true;       ///< selected, and no prompt has the keys: its caret is the one being typed at
    Viewport    vp{};
    Display     display{};
    Interaction ix{};

    [[nodiscard]] Element view() const;

    /// Buffer position under a cell local to the text column (clamped to text).
    [[nodiscard]] static Pos pos_at(const Text& t, int top, int hscroll, Cell local) noexcept;
    /// The same in a window that shows some of its text as something else (folds, hints, Lisp's strings).
    [[nodiscard]] static Pos pos_at(const Viewport& vp, Cell local) noexcept;
    /// Cell of `p` local to the text column; nullopt if scrolled out of view.
    [[nodiscard]] static std::optional<Cell> cursor_offset(const Viewport& vp, Extent area) noexcept;

private:
    [[nodiscard]] Element render(int w, int h) const;
    [[nodiscard]] Element line(int li, int width) const;
};

} // namespace eemacs::tui
