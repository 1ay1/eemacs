#pragma once
// eemacs::office — a Word file from before 2007 (.doc), taken apart: its letters
// in their order, and what is said of any of them. doc.cpp makes a page of it.

#include "art.hpp"
#include "lists.hpp"
#include "ole.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace eemacs::office {

/// How a letter looks.
struct DocLook {
    bool bold = false, italic = false, strike = false, under = false, mark = false, caps = false, hidden = false;
    bool gone = false, fresh = false;        // taken out, put in: a change nobody accepted
    bool special = false, object = false;    // not a letter but a picture, a note...
    int  lift = 0;
    std::uint32_t font = 0, picture = ~0u;   // `picture`: where in the file it is
    std::uint32_t sign = 0;                  // a letter of another font: that font, and the letter << 16
};
/// What a paragraph is.
struct DocPara {
    std::uint32_t style = 0;
    char side = 0;
    int  list = 0, level = 0, outline = -1;
    bool in_table = false, row_ends = false, inner_cell = false, new_page = false;
    int  deep = 0;       // in how many tables
    Bytes columns;       // of a row that ends: where its cells begin
};
struct DocStyle {
    std::string name;
    std::uint32_t is = 0, based = 0;   // `is`: Word's own number for it
    int     heading = 0;
    bool    title = false, contents = false, quote = false, code = false, letters = false;
    Bytes   of_para, of_letters;
    DocLook look;
    DocPara para;
};

class DocFile {
  public:
    explicit DocFile(Bytes file);   // Trouble when it can't be read

    enum Story : std::uint8_t { kText, kFoot, kHeads, kMacros, kRemarks, kEnds, kBoxes, kStories };
    using Range = std::pair<std::size_t, std::size_t>;
    [[nodiscard]] Range story(Story s) const { return stories_[s]; }
    [[nodiscard]] const std::u16string& letters() const { return letters_; }
    [[nodiscard]] DocPara para(std::size_t at) const;
    /// How the letter at `at` looks in a paragraph of that style, and where it stops looking so.
    [[nodiscard]] std::pair<DocLook, std::size_t> look(std::size_t at, std::uint32_t style) const;
    [[nodiscard]] const DocStyle& style(std::uint32_t n) const { return n < styles_.size() ? styles_[n] : none_; }
    [[nodiscard]] const std::string& font(std::uint32_t n) const { return n < fonts_.size() ? fonts_[n] : none_.name; }
    /// Table `n` of the file's own tables: places in a story, and what is said of each.
    [[nodiscard]] Bytes table(int n) const;
    struct Places { std::vector<std::uint32_t> at; std::vector<Bytes> of; };
    [[nodiscard]] Places places(int n, std::size_t each) const;
    /// Whether a page ends where a section does.
    [[nodiscard]] bool page_ends(std::size_t at) const;
    [[nodiscard]] Bytes data() const { return old_ ? main_ : bytes(data_); }
    [[nodiscard]] Bytes main() const { return main_; }
    [[nodiscard]] bool old() const { return old_; }

    Lists lists;

  private:
    struct Piece { std::size_t from = 0, to = 0, at = 0; bool wide = false; Bytes also; };
    struct Run { std::size_t from = 0, to = 0; Bytes says; };
    void read_letters();
    void read_runs(int table, bool paragraphs, std::vector<Run>& to);
    void read_styles();
    void read_fonts();
    void read_lists();
    std::size_t read_level(Bytes b, std::size_t at, Lists::Level& to) const;
    [[nodiscard]] const Piece* piece(std::size_t at) const;
    [[nodiscard]] static const Run* run(const std::vector<Run>& runs, std::size_t at);
    void say(Bytes says, DocLook& look, const DocLook& usual) const;
    void say(Bytes says, DocPara& para) const;

    std::string           held_, tables_, data_;
    Bytes                 main_, about_;   // the letters' file, and the one with the tables
    bool                  old_ = false;    // Word 6 and 95
    std::string           charset_ = "windows-1252";
    std::u16string        letters_;
    std::vector<Piece>    pieces_;
    std::vector<Run>      looks_, paras_;
    std::vector<DocStyle> styles_;
    std::vector<std::string> fonts_;
    DocStyle              none_;
    Range                 stories_[kStories]{};
};

} // namespace eemacs::office
