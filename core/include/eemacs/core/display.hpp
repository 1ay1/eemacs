#pragma once
// eemacs::core — what a window displays where it differs from the buffer's
// text: Emacs's invisible text (folding, with or without an ellipsis),
// `display' strings that replace text, and overlay before/after-strings
// (inlay hints, completion previews). Frontend-neutral: the engine reports
// DisplayEdits in buffer coordinates, a DisplayMap answers what each line
// shows and where each column lands.

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <eemacs/core/document.hpp>

namespace eemacs::core {

/// [beg, end) shown as `text` instead: beg == end inserts it, empty text
/// with beg < end hides the range. A range may span lines (a fold).
struct DisplayEdit {
    TextPos       beg{}, end{};
    std::string   text;            // UTF-8, one line
    std::uint16_t face = 0;        // a FaceSet::styles id, 0 = default
    friend bool operator==(const DisplayEdit&, const DisplayEdit&) = default;
};

class DisplayMap {
  public:
    /// One line's edits in columns, sorted, non-overlapping.
    struct LineEdit {
        int           beg = 0, end = 0;   // code points
        std::string   text;
        std::uint16_t face = 0;
        int           width = 0;          // code points of text
        friend bool operator==(const LineEdit&, const LineEdit&) = default;
    };

    DisplayMap() = default;
    /// The map of `edits` over `doc` (edits outside the document dropped).
    [[nodiscard]] static std::shared_ptr<const DisplayMap> build(std::span<const DisplayEdit> edits, const Document& doc);

    [[nodiscard]] bool empty() const noexcept { return hidden_.empty() && lines_.empty(); }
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
    [[nodiscard]] const std::vector<LineEdit>* find(int l) const noexcept;
};

} // namespace eemacs::core
