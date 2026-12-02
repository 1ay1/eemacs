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
    friend bool operator==(const ImageSpec& a, const ImageSpec& b) noexcept { return a.key == b.key; }
};

/// An image's natural size in pixels: :width/:height (one given keeps the
/// aspect), then :max-width/:max-height, then :scale — as Emacs sizes it.
[[nodiscard]] std::pair<float, float> image_display_size(const ImageSpec& s, float natural_w, float natural_h) noexcept;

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
    [[nodiscard]] static std::shared_ptr<const DisplayMap> build(std::span<const DisplayEdit> edits, const Document& doc);

    /// This map with its images sized for a cell of `cell_w` x `line_h`: each
    /// covers ceil(w / cell_w) columns, and a line with a picture taller than
    /// a line gets extra rows (Emacs makes the line that tall).
    [[nodiscard]] std::shared_ptr<const DisplayMap> with_images(const std::function<ImageFit(int)>& fit, float cell_w,
                                                                float line_h) const;

    [[nodiscard]] bool empty() const noexcept { return hidden_.empty() && lines_.empty(); }
    /// Rows line `l` takes beyond its own (a tall image on it).
    [[nodiscard]] int extra_rows(int l) const noexcept;
    /// Extra rows of the lines in [a, b).
    [[nodiscard]] int extra_in(int a, int b) const noexcept;
    /// Is line `l` folded away (part of an invisible range that spans lines)?
    [[nodiscard]] bool hidden(int l) const noexcept;
    /// The first line at or after `l` that is shown.
    [[nodiscard]] int next_shown(int l) const noexcept;
    /// How many lines in [a, b) are folded away.
    [[nodiscard]] int hidden_in(int a, int b) const noexcept;
    /// Line `l`'s edits (empty for most lines).
    [[nodiscard]] std::span<const LineEdit> edits(int l) const noexcept;
    /// The display column of buffer column `col` on line `l` (inserted text
    /// before it counts; a column inside a hidden range lands at its start).
    [[nodiscard]] int display_col(int l, int col) const noexcept;
    /// The buffer column shown at display column `dcol` on line `l`.
    [[nodiscard]] int buffer_col(int l, int dcol) const noexcept;
    /// Changes whenever line `l`'s edits do (a renderer's row cache key).
    [[nodiscard]] std::uint64_t line_hash(int l) const noexcept;

  private:
    std::vector<std::pair<int, int>>                    hidden_;   // [first, last] ranges, sorted
    std::vector<std::pair<int, std::vector<LineEdit>>> lines_;    // sorted by line
    std::vector<std::pair<int, int>>                    extra_;    // (line, extra rows), sorted
    [[nodiscard]] const std::vector<LineEdit>* find(int l) const noexcept;
};

} // namespace eemacs::core
