#pragma once
// eemacs::core — Markdown as a document: blocks of styled spans, for a
// preview. CommonMark's everyday part and GitHub's tables, task lists and
// strikethrough; what it doesn't know stays as text.

#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core::markdown {

struct Span {
    std::string text;
    bool        bold = false, italic = false, code = false, strike = false;
    std::string link;   // where it leads, "" for none
};

struct Block {
    enum class Kind { heading, paragraph, item, quote, code, rule, table };
    Kind              kind = Kind::paragraph;
    int               level = 0;      // a heading's 1-6; an item's nesting, from 0
    std::string       marker;         // an item's: "•" "3." "☐" "☑"
    std::vector<Span> spans;
    std::string       text, lang;     // code
    std::vector<std::vector<std::vector<Span>>> rows;   // a table's, the first its heading
};

[[nodiscard]] std::vector<Span>  inline_spans(std::string_view s);
[[nodiscard]] std::vector<Block> parse(std::string_view text);

} // namespace eemacs::core::markdown
