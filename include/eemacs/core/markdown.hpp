#pragma once
// eemacs::core — Markdown as a document: blocks of styled spans, for a
// preview. CommonMark's everyday part and GitHub's: tables with their
// columns' sides, task lists, strikethrough, alerts (> [!NOTE]), footnotes,
// links by name ([text][name]), pictures, character references, and the
// HTML a README uses (<br> <kbd> <img>); what it doesn't know stays as text.
// Quotes hold blocks of any kind, as deep as they are written, and what is
// written under a list's item belongs to it.

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core::markdown {

struct Span {
    std::string text;
    bool        bold = false, italic = false, code = false, strike = false;
    std::string link;   // where it leads, "" for none
    bool        image = false;   // a picture: `link` is its file or address, `text` what stands for it
};

struct Block {
    enum class Kind { heading, paragraph, item, quote, code, rule, table };
    Kind              kind = Kind::paragraph;
    int               level = 0;      // a heading's 1-6; an item's nesting, from 0
    std::string       marker;         // an item's: "•" "3." "☐" "☑"
    std::vector<Span> spans;
    std::string       text, lang;     // code
    std::vector<std::vector<std::vector<Span>>> rows;   // a table's, the first its heading
    std::string       align;          // a table's columns: 'l' 'c' 'r' each
    int               line = 0;       // the line of the text it starts on, from 0
    int               quote = 0;      // how many quotes it is in (a `quote` is a paragraph in one)
    int               indent = 0;     // how many list items it is under (a paragraph or code that belongs to an item)
    std::string       alert;          // of a quote that opens with [!NOTE]: "note" "tip" "important" "warning" "caution"
    std::string       anchor;         // a heading's name as a link to it writes it ("getting-started"); a footnote's
};

[[nodiscard]] std::vector<Span>  inline_spans(std::string_view s);
[[nodiscard]] std::vector<Block> parse(std::string_view text);

} // namespace eemacs::core::markdown
