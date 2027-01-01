#pragma once
// eemacs::core — what a window displays where it differs from the buffer's
// text: Emacs's invisible text (folding, with or without an ellipsis),
// `display' strings that replace text, and overlay before/after-strings
// (inlay hints, completion previews). Frontend-neutral: the engine reports
// DisplayEdits in buffer coordinates, a DisplayMap answers what each line
// shows and where each column lands.

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <eemacs/core/document.hpp>

namespace eemacs::core {

/// An image Lisp displays (insert-image, put-image, svg.el): its `image'
/// spec, as the frontend needs it to decode and size the picture.
struct ImageSpec {
    std::uint64_t key = 0;        // equal specs, equal keys (the frontend's cache)
    std::string   type;           // "svg", "png", "" (from the data / file name)
    std::string   file;           // absolute, or ""
    std::shared_ptr<const std::string> data;   // :data, or null
    int           width = 0, height = 0;          // :width / :height in pixels (0: natural)
    int           max_width = 0, max_height = 0;  // :max-width / :max-height (0: none)
    float         scale = 1;
    std::string   ink, ground;    // "#rrggbb": what is drawn in no colour of its own (XBM, an SVG icon), and behind it; ""
    bool          mask = false;   // only its shape counts: it comes out white, to be drawn in any colour
    float         under = -1;     // a web page's: how light what is under it is (web_view.hpp seen_alpha); -1: no matter
    friend bool operator==(const ImageSpec& a, const ImageSpec& b) noexcept { return a.key == b.key; }
};

/// An image's natural size in pixels: :width/:height (one given keeps the
/// aspect), then :max-width/:max-height, then :scale — as Emacs sizes it.
[[nodiscard]] std::pair<float, float> image_display_size(const ImageSpec& s, float natural_w, float natural_h) noexcept;

/// The cells `s` takes: a wide letter two, an accent on the letter before it none.
[[nodiscard]] int text_cells(std::string_view s) noexcept;

/// [beg, end) shown as `text` instead: beg == end inserts it, empty text
/// with beg < end hides the range. A range may span lines (a fold).
/// `image` (1-based, into the window's images) shows that picture instead.
struct DisplayEdit {
    TextPos       beg{}, end{};
    std::string   text;            // UTF-8, one line
    std::uint16_t face = 0;        // a FaceSet::styles id, 0 = default
    int           image = 0;
    friend bool operator==(const DisplayEdit&, const DisplayEdit&) = default;
};

class DisplayMap {
  public:
    /// One line's edits in columns, sorted, non-overlapping.
    struct LineEdit {
        int           beg = 0, end = 0;   // code points
        std::string   text;
        std::uint16_t face = 0;
        int           width = 0;          // code points of text (an image: the columns it covers)
        int           image = 0;          // 1-based into the window's images, 0: text
        bool          own = false;        // the buffer's own character, just wider than a cell (with_cells)
        // an image as the frontend sized it (with_images): its texture and pixels
        std::uint32_t handle = 0;
        float         px_w = 0, px_h = 0;
        friend bool operator==(const LineEdit&, const LineEdit&) = default;
    };
    /// How a frontend shows image `i` (1-based): its texture handle (0: not
    /// decoded yet) and size in pixels.
    struct ImageFit {
        std::uint32_t handle = 0;
        float         w = 0, h = 0;
    };

    DisplayMap() = default;
    /// The map of `edits` over `doc` (edits outside the document dropped).
    [[nodiscard]] static std::shared_ptr<const DisplayMap> build(std::span<const DisplayEdit> edits, const Document& doc,
                                                                 int tab_width = 8);

    /// This map with its images sized for a cell of `cell_w` x `line_h`: each
    /// covers ceil(w / cell_w) columns, and a line with a picture taller than
    /// a line gets extra rows (Emacs makes the line that tall).
    [[nodiscard]] std::shared_ptr<const DisplayMap> with_images(const std::function<ImageFit(int)>& fit, float cell_w,
                                                                float line_h) const;

    /// This map in cells: a tab reaches to its next stop and an East Asian
    /// or emoji character covers two, as `own` edits. Worked out per line
    /// when asked, so a long file of tabs costs nothing until it's shown.
    [[nodiscard]] std::shared_ptr<const DisplayMap> with_cells() const;
    [[nodiscard]] int tab_width() const noexcept { return tab_; }

    /// This map with lines longer than `cols` cells continued on further rows,
    /// broken after a space where there is one and indented as the line is
    /// (soft wrap). Lines of tens of thousands of characters stay on one row.
    [[nodiscard]] std::shared_ptr<const DisplayMap> with_wrap(int cols) const;
    /// This map after `n` characters were typed into line `l` at column `col`
    /// (n < 0: the -n before `col` taken out), over `doc`, the text since: the
    /// line's edits from there on move with its text. What a frontend shows of
    /// a key until Lisp's own map of it comes.
    [[nodiscard]] std::shared_ptr<const DisplayMap> typed(const Document& doc, int l, int col, int n) const;
    /// Where a wrapped line's rows after the first start: the buffer column
    /// and its display column. Empty: the line is on one row.
    struct RowStart { int col = 0, dcol = 0; };
    struct Rows { std::vector<RowStart> next; int indent = 0; };   // indent: cells before a continued row
    [[nodiscard]] const Rows& rows(int l) const;
    /// The row of line `l` that shows column `col`, and the cell it is at.
    struct Cell { int row = 0, x = 0; };
    [[nodiscard]] Cell cell_of(int l, int col) const;
    /// The buffer column at cell `x` of row `row`.
    [[nodiscard]] int col_at(int l, int row, int x) const;

    /// Right-to-left text. A line that has any (Hebrew, Arabic...) is drawn in
    /// visual order: UAX #9 with the line's base direction left to right, as
    /// code is. `levels` is each column's embedding level, empty when the line
    /// has none to reorder (found by a scan of its bytes: nearly every line).
    /// For such a line cell_of says where the caret of a position stands (the
    /// right edge of a right-to-left letter: where reading it begins) and
    /// col_at which position a place between two cells is.
    [[nodiscard]] bool rtl(int l) const;
    [[nodiscard]] std::vector<std::uint8_t> levels(int l) const;
    /// The cells column `col`'s character is drawn in.
    struct Span { int row = 0, x = 0, w = 0; };
    [[nodiscard]] Span span_of(int l, int col) const;

    [[nodiscard]] bool empty() const noexcept { return hidden_.empty() && lines_.empty(); }
    /// Rows line `l` takes beyond its own (a tall image on it, soft wrap).
    [[nodiscard]] int extra_rows(int l) const;
    /// Extra rows of the lines in [a, b).
    [[nodiscard]] int extra_in(int a, int b) const;
    /// Is line `l` folded away (part of an invisible range that spans lines)?
    [[nodiscard]] bool hidden(int l) const noexcept;
    /// The first line at or after `l` that is shown.
    [[nodiscard]] int next_shown(int l) const noexcept;
    /// How many lines in [a, b) are folded away.
    [[nodiscard]] int hidden_in(int a, int b) const noexcept;
    /// Line `l`'s edits (empty for most lines).
    [[nodiscard]] std::vector<LineEdit> edits(int l) const;
    /// Does line `l` show just its text, a cell a character? (edits() is empty.)
    [[nodiscard]] bool plain(int l) const;
    /// The display column of buffer column `col` on line `l` (inserted text
    /// before it counts; a column inside a hidden range lands at its start).
    [[nodiscard]] int display_col(int l, int col) const;
    /// The buffer column shown at display column `dcol` on line `l`.
    [[nodiscard]] int buffer_col(int l, int dcol) const;
    /// Changes whenever line `l`'s edits do (a renderer's row cache key).
    [[nodiscard]] std::uint64_t line_hash(int l) const;

  private:
    std::vector<std::pair<int, int>>                    hidden_;   // [first, last] ranges, sorted
    std::vector<std::pair<int, std::vector<LineEdit>>> lines_;    // sorted by line
    std::vector<std::pair<int, int>>                    extra_;    // (line, extra rows), sorted
    Document                                            doc_;
    int                                                 tab_ = 8;
    bool                                                cells_ = false;
    int                                                 wrap_ = 0;
    mutable std::unordered_map<int, Rows>               rows_;     // worked out so far (one thread's map)
    struct Bidi {   // a right-to-left line as drawn, by column
        std::vector<std::uint8_t> level;
        std::vector<int>          row, x, w;   // each column's row, first cell and cells
        std::vector<int>          start, end;  // each row's first cell, and the one after its last
    };
    mutable std::unordered_map<int, Bidi>               bidi_;
    [[nodiscard]] const Bidi* bidi(int l) const;
    [[nodiscard]] const std::vector<LineEdit>* find(int l) const noexcept;
};

} // namespace eemacs::core
