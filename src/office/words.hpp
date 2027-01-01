#pragma once
// eemacs::office — Markdown, written. A file's words are never taken for
// Markdown's own signs, and what is written here is read back as it was meant.

#include "zip.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::office {

struct Look {
    bool        bold = false, italic = false, strike = false, code = false, under = false, mark = false;
    int         lift = 0;   // 1: above the line, -1: below it
    std::string link;
    bool operator==(const Look&) const = default;
};

/// `s` so that Markdown shows it as it is.
[[nodiscard]] std::string escaped(std::string_view s);
/// An address between a link's parentheses; "" for one that runs something.
[[nodiscard]] std::string address(std::string_view s);
[[nodiscard]] std::string trimmed(std::string_view s);
[[nodiscard]] std::string lower(std::string_view s);
[[nodiscard]] std::string base64(std::string_view s);   // what it stands for
[[nodiscard]] std::string quoted_printable(std::string_view s);   // "caf=C3=A9": the same
/// "1 May 2024"; without what is 0 of it.
[[nodiscard]] std::string day_said(int y, int m, int d);
/// 1,234,567 bytes as "1.2 MB".
[[nodiscard]] std::string said_size(std::uint64_t bytes);

/// The words of a paragraph, piece by piece as they look.
class Words {
  public:
    void add(std::string_view plain, const Look& look = {});
    void raw(std::string markdown, const std::string& link = {});   // a picture, a formula, a note's mark
    [[nodiscard]] bool empty() const;   // nothing to be seen
    [[nodiscard]] std::string plain() const;
    [[nodiscard]] std::string take();   // the Markdown, on one line
    /// Are all its words code (a program's listing, line by line)?
    [[nodiscard]] bool all_code() const;

  private:
    struct Piece { std::string text; Look look; bool raw = false; };
    std::vector<Piece> pieces_;
};

using Rows = std::vector<std::vector<std::string>>;

/// The document's blocks, one after the other; or, `cell`, those of a table's cell, which holds lines and not blocks.
class Page {
  public:
    explicit Page(bool cell = false) : cell_(cell) {}
    void block(std::string_view markdown);
    void heading(int level, std::string words);
    void paragraph(std::string words, char side = 'l', int quote = 0);
    /// An item of a list `level` deep (from 0). `label`: "" is a bullet, "3." or "3)" a number, anything else is written before it.
    void item(int level, std::string_view label, std::string words);
    void more(std::string words);   // another paragraph of the item before it
    void rule();   // a page's end; never two, never first or last
    void code(std::string_view text, std::string_view lang = {});
    void table(Rows rows, std::string_view align = {});   // cells are Markdown; the first row is the heading
    void picture(const std::string& file, std::string_view alt, double w = 0, double h = 0);
    void fold(std::string_view summary, std::string_view markdown);
    [[nodiscard]] bool empty() const { return out_.empty(); }
    [[nodiscard]] bool cell() const { return cell_; }
    [[nodiscard]] std::string take();

  private:
    void apart();
    void line(std::string_view words);   // in a cell
    struct Level { int column = 0; long n = 0; char mark = 0; };
    std::string        out_;
    std::vector<Level> list_;
    bool               rule_ = false, cell_ = false;
};

/// `text`'s lines each under `prefix`.
[[nodiscard]] std::string under(std::string_view text, std::string_view prefix);
/// Words on one line for a cell: its blocks one under the other.
[[nodiscard]] std::string in_cell(std::string_view markdown);
[[nodiscard]] std::string picture_tag(const std::string& file, std::string_view alt, double w = 0, double h = 0);

/// Where a document's pictures go: files named by what is in them, in the folder given.
class Pictures {
  public:
    explicit Pictures(std::string folder) : folder_(std::move(folder)) {}
    /// Its file; "" when it is of a kind that can't be shown.
    [[nodiscard]] std::string keep(std::string_view bytes);

  private:
    std::string folder_;
    std::size_t left_ = 600u << 20;
    int         count_ = 0;
};

} // namespace eemacs::office
