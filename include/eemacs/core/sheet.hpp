#pragma once
// eemacs::core — rows and columns kept as text: a CSV or TSV file read as a
// table, for both frontends' Sheet widget. The text is kept whole and only
// where each row begins is noted, so a file of a million rows is a table in
// the time it takes to look for its line ends; a row's cells are found when
// the row is drawn.
//
//   Sheet       what the file says: columns, cells, which line a row is on
//   SheetView   where a reader is in it: the cell picked, the order of the
//               rows, columns made wider. A large file is read, sorted and
//               added up on a thread of its own, never while a key waits.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <eemacs/core/document.hpp>

namespace eemacs::core {

/// The number a cell says: "12", "-3.5", "1,204.50", "$9", "12%"; nullopt for any other text.
[[nodiscard]] std::optional<double> cell_number(std::string_view cell) noexcept;
/// `v` as a person writes it: 1,204.5
[[nodiscard]] std::string said_number(double v);

class Sheet {
  public:
    static constexpr int kMostColumns = 4096, kWidest = 40;

    struct Column {
        std::string name;             // its header, or "Column 3"
        int         width = 4;        // cells its text takes, kWidest at most
        bool        number = false;   // its cells are numbers: they line up on the right
    };
    /// Read `text`; `separator` 0 finds out which one it uses.
    [[nodiscard]] static std::shared_ptr<const Sheet> read(std::string text, char separator = 0);

    [[nodiscard]] int rows() const noexcept { return static_cast<int>(starts_.size()) - first_; }   // without the header
    [[nodiscard]] int columns() const noexcept { return static_cast<int>(columns_.size()); }
    [[nodiscard]] const Column& column(int c) const noexcept { return columns_[static_cast<std::size_t>(c)]; }
    [[nodiscard]] char separator() const noexcept { return separator_; }
    [[nodiscard]] bool header() const noexcept { return first_ == 1; }

    /// The cells of row `r` (-1: the header) as they stand in the file, quotes and all.
    void cells(int r, std::vector<std::string_view>& out) const;
    /// What a cell says, without its quotes.
    [[nodiscard]] static std::string plain(std::string_view cell);
    [[nodiscard]] std::string cell(int r, int c) const;

    /// The line of the file row `r` begins on (0-based), and the row that line belongs to.
    [[nodiscard]] int line(int r) const noexcept;
    [[nodiscard]] int row_at(int line) const noexcept;
    /// How many lines of the file row `r` takes.
    [[nodiscard]] int lines(int r) const noexcept;
    /// Where a cell stands in the file: its line and, in characters, its place on it and its length.
    struct Place { int line = 0, col = 0, length = 0; bool there = false; };   // !there: the row ends before it
    [[nodiscard]] Place place(int r, int c) const;

    /// The rows in the order of column `c`: numbers by size, words by their
    /// letters whatever their case, the empty ones last either way.
    [[nodiscard]] std::vector<std::uint32_t> sorted(int c, bool down) const;

    /// What the cells of a column come to.
    struct About { int values = 0, empty = 0, different = 0, numbers = 0; double sum = 0, least = 0, most = 0; };
    [[nodiscard]] About about(int c) const;

  private:
    [[nodiscard]] std::string_view record(std::size_t i) const noexcept;

    std::string                 text_;
    std::vector<std::uint64_t>  starts_;   // where each record begins
    std::vector<std::uint32_t>  lines_;    // the line it is on; empty when record i is line i
    std::vector<Column>         columns_;
    char                        separator_ = ',';
    int                         first_ = 0;   // the record row 0 is: 1 after a header
};

class SheetView {
  public:
    using Wake = std::function<void()>;   // called on another thread: something came, draw again

    /// The table `text` is now. `name` is the file's (its ending says what separates the cells).
    void show(const Document& text, std::string_view name, const Wake& wake);

    [[nodiscard]] const Sheet* sheet() const noexcept { return sheet_.get(); }   // null while it is first read
    [[nodiscard]] const std::shared_ptr<const Sheet>& shared() const noexcept { return sheet_; }
    /// Goes up when anything that is drawn did.
    [[nodiscard]] std::uint64_t changes() const noexcept { return changes_; }

    /// The cell picked: `row` counts as they are shown, record() says which row of the file that is.
    [[nodiscard]] int row() const noexcept { return row_; }
    [[nodiscard]] int col() const noexcept { return col_; }
    [[nodiscard]] int record(int shown) const noexcept;
    void pick(int row, int col) noexcept;
    /// The other corner of what is chosen moves to `row`, `col` (Shift, a drag).
    void extend(int row, int col) noexcept;
    struct Range { int top = 0, left = 0, bottom = 0, right = 0; [[nodiscard]] bool one() const noexcept { return top == bottom && left == right; } };
    [[nodiscard]] Range chosen() const noexcept;
    /// What is chosen, for another program: a tab between cells, a line for each row.
    [[nodiscard]] std::string copied() const;
    enum class Move : std::uint8_t { left, right, up, down, page_up, page_down, home, end, first, last };
    void move(Move m, int page, bool extending = false) noexcept;
    /// The row a line of the file is on, picked (Find went there).
    void pick_line(int line, std::string_view found = {});
    /// Once after each of these: the picked cell has to be brought into view.
    [[nodiscard]] bool take_reveal() noexcept { return std::exchange(reveal_, false); }

    /// Up, then down, then as in the file; or the way `down` says.
    void sort(int c);
    void sort(int c, std::optional<bool> down);   // nullopt: as in the file
    [[nodiscard]] int sorted_by() const noexcept { return by_; }   // -1: as in the file
    [[nodiscard]] bool sorted_down() const noexcept { return down_; }

    [[nodiscard]] int width(int c) const noexcept;
    void set_width(int c, int cells);   // 0: its own again

    /// The line under the table: the picked cell in full, and what its column comes to.
    [[nodiscard]] std::string said() const;
    [[nodiscard]] std::string summed() const;

  private:
    struct Desk;   // what the other threads put down
    void take();
    void arrange();
    void add_up();

    std::shared_ptr<Desk>              desk_;
    Wake                               wake_;
    std::optional<Document>            of_;        // the text `sheet_` is of
    std::shared_ptr<const Sheet>       sheet_;
    std::shared_ptr<const std::vector<std::uint32_t>> order_;
    std::vector<int>                   widths_;
    int                                row_ = 0, col_ = 0, from_row_ = 0, from_col_ = 0, by_ = -1;
    bool                               down_ = false, reveal_ = false;
    int                                about_of_ = -1;
    std::optional<Sheet::About>        about_;
    std::uint64_t                      changes_ = 1;
};

} // namespace eemacs::core
