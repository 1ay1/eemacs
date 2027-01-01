#pragma once
// eemacs::core — Markdown as a document: blocks of styled spans, for a
// preview, and as a page of HTML. CommonMark (its whole specification), what
// GitHub adds (tables, task lists, strikethrough, alerts, footnotes, maths,
// :emoji:, bare addresses), and the HTML a README is written with: centred
// headers, <details>, <picture>, tables and lists as tags, sized pictures.
// Quotes hold blocks of any kind, as deep as they are written, and what is
// written under a list's item belongs to it.

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core::markdown {

struct Span {
    std::string text;
    bool        bold = false, italic = false, code = false, strike = false;
    std::string link;   // where it leads, "" for none
    bool        image = false;   // a picture: `link` is its file or address, `text` what stands for it
    bool        math = false;    // a formula: `text` is its TeX
    bool        mark = false, under = false, small = false;
    int         lift = 0;        // 1: above the line (<sup>), -1: below it (<sub>)
    float       w = 0, h = 0;    // a picture's size as the text asks for it, 0 for its own
    bool        percent = false; // `w` is a share of the page's width, in hundredths
    std::string dark;            // the picture to show instead on a dark page, "" for the same
    std::string to;              // a picture that is a link: where it leads
};

struct Block {
    enum class Kind { heading, paragraph, item, quote, code, rule, table, math, fold };
    Kind              kind = Kind::paragraph;
    int               level = 0;      // a heading's 1-6; an item's nesting, from 0
    std::string       marker;         // an item's: "•" "3." "☐" "☑", "" for one without
    std::vector<Span> spans;          // a fold's: its summary
    std::string       text, lang;     // code; math (its TeX)
    std::vector<std::vector<std::vector<Span>>> rows;   // a table's, the first its heading
    std::string       align;          // a table's columns: 'l' 'c' 'r' each
    int               line = 0;       // the line of the text it starts on, from 0
    int               quote = 0;      // how many quotes it is in (a `quote` is a paragraph in one)
    int               outer = 0;      // how many list items those quotes are under
    int               indent = 0;     // how many list items it is under, inside its quotes (not an item itself)
    std::string       alert;          // of a quote that opens with [!NOTE]: "note" "tip" "important" "warning" "caution"
    std::string       anchor;         // a heading's name as a link to it writes it ("getting-started"); a footnote's
    std::vector<std::string> names;   // others it goes by (<a name="...">, a footnote's mark in it: "fnref-1")
    char              side = 'l';     // where its lines stand: 'l' 'c' 'r'
    int               fold = -1;      // the fold it is in (its place among the blocks), -1 for none
    bool              open = false;   // a fold that is written open
    bool              loose = false;  // an item of a list with air between its items
    bool              plain_head = false;   // a table without a heading: its first row is as the others
};

/// GitHub's names for headings: "Getting started!" is getting-started, the second one getting-started-1.
class Slugs {
public:
    [[nodiscard]] std::string next(std::string_view heading);
private:
    std::map<std::string, int> seen_;
};

[[nodiscard]] std::vector<Span>  inline_spans(std::string_view s);
[[nodiscard]] std::vector<Block> parse(std::string_view text);

/// The document as a page of its own: its style, its maths and its diagrams
/// are in it, and it asks nobody for anything. `picture` gives a picture's
/// bytes as a data: address ("" leaves its own address in the page).
struct PageOptions {
    std::string title;
    std::function<std::string(std::string_view file)> picture;
};
[[nodiscard]] std::string page(std::string_view text, const PageOptions& o = {});
/// The picture `name` beside the documents in `dir` as a data: address, "" when it can't be read (or is very large).
[[nodiscard]] std::string picture_data(const std::string& dir, std::string_view name);

} // namespace eemacs::core::markdown
