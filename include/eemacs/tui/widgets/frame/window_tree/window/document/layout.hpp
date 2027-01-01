#pragma once
// Document › layout: Markdown's blocks as rows of cells.
//
// A pure function of the blocks, a width and the folds the reader turned: it
// draws nothing and knows no window. Every row fits the width; what can be
// clicked on it is a segment that names its Act.

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <maya/style/style.hpp>

#include <eemacs/core/markdown.hpp>

#include <eemacs/tui/core/pictures.hpp>

namespace eemacs::tui::document {

/// A stretch of one style; or a row of a picture, its text the room for it.
struct Seg {
    std::string text;
    maya::Style style{};
    int         act = -1;   // what a click on it does (Layout::acts), -1: nothing
    int         pic = -1;   // the picture (Layout::pictures), and which of its rows
    int         slice = 0;
    int         rows = 1;   // for flow: how many rows of the page it takes
};
[[nodiscard]] int width_of(const std::vector<Seg>& segs) noexcept;

struct Row {
    std::vector<Seg> segs;
    int              line = 0;   // the line of the text it shows
};

/// Something to click, or to reach with Tab and Enter.
struct Act {
    enum class Kind { link, task, fold };
    Kind        kind = Kind::link;
    std::string to;         // a link's address; a fold's key
    int         line = 0;   // a task's line of the text
    int         row = 0;    // the first row it is on
};

/// The folds that are not as the text has them, by `fold_key`.
using Folds = std::set<std::string>;
/// What a fold is known by while the text around it changes: its summary, and which of that name it is.
[[nodiscard]] std::vector<std::string> fold_keys(const std::vector<eemacs::core::markdown::Block>& doc);

/// A picture of the text: its file, and its place among the words.
struct Place {
    std::string file;
    PictureBox  box;
};
/// Where a picture goes in `most` cells; nullopt: its words stand for it.
using Placing = std::function<std::optional<Place>(const eemacs::core::markdown::Span&, int most)>;

struct Layout {
    std::vector<Row>                 rows;
    std::vector<Act>                 acts;
    std::vector<Place>               pictures;
    std::map<std::string, int>       anchors;   // a heading's or a footnote's name: its row
    std::vector<std::pair<int, int>> marks;     // (line of the text, row), both rising

    /// The row that shows `line` of the text (between two marks: as far on as the text is).
    [[nodiscard]] int row_of(double line) const noexcept;
    /// The act under cell `x` of `row`, -1 for none.
    [[nodiscard]] int act_at(int row, int x) const noexcept;
};
[[nodiscard]] Layout lay_out(const std::vector<eemacs::core::markdown::Block>& doc, int width, const Folds& turned = {}, const Placing& placing = {});

/// `in` wrapped between words to rows of `width` cells, standing at `side`
/// ('l' 'c' 'r'). A no-break space holds its neighbours together.
/// Words beside a picture stand at its foot.
[[nodiscard]] std::vector<std::vector<Seg>> flow(const std::vector<Seg>& in, int width, char side = 'l');
/// How wide `in` is on one line, and its widest word.
[[nodiscard]] std::pair<int, int> measure(const std::vector<Seg>& in);

/// A formula within a line, as plain Unicode: x², (a+b)/2, √(x+1).
[[nodiscard]] std::string inline_math(std::string_view tex);
/// A formula of its own, stacked: fractions, sums with their limits, matrices.
[[nodiscard]] std::vector<std::vector<Seg>> display_math(std::string_view tex);

} // namespace eemacs::tui::document
