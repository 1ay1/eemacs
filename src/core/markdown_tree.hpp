#pragma once
// eemacs::core — Markdown's syntax tree, between its text and what is shown of
// it: CommonMark 0.31 (every example of its specification, core tests) and,
// with `github`, what GitHub adds and what documents use beside it: tables,
// task lists, strikethrough, bare addresses, footnotes, alerts, maths, :emoji:,
// ==marks==, front matter.
//
// Two passes, as the specification reads: lines into blocks (markdown_blocks),
// then each block's text into spans (markdown_inline), once every link name in
// the document is known.

#include <functional>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core::markdown::tree {

struct Inline {
    enum class Kind { text, soft, hard, code, emph, strong, strike, mark, link, image, html, math, note };
    Kind              kind = Kind::text;
    std::string       text;             // text, code, html (the tag as written), math; a note's name
    std::string       dest, title;      // a link's or a picture's
    bool              display = false;  // maths written $$so$$
    std::list<Inline> kids;
    int               deep = 0;         // how many spans are in one another in it
};

struct Node {
    enum class Kind { document, quote, list, item, paragraph, heading, code, html, rule, table, math, note };
    Kind        kind = Kind::document;
    int         line = 0;             // the line of the text it starts on, from 0
    int         level = 0;            // a heading's
    std::string text;                 // a leaf's, as written
    std::string info;                 // a fence's; a note's name; an alert's ("warning") on a quote
    bool        fenced = false;       // code between fences, not indented
    bool        ordered = false, tight = true;   // a list's
    char        mark = 0;             // what its items begin with: - + * . )
    int         start = 1;
    char        task = 0;             // an item's: 0, ' ' or 'x'
    std::list<Inline>      spans;     // a paragraph's, a heading's
    std::string            align;     // a table's columns: '-' 'l' 'c' 'r' each
    std::vector<std::vector<std::list<Inline>>> rows;   // its cells, the first row its heading
    std::vector<std::unique_ptr<Node>>          kids;
    Node*       parent = nullptr;

    // while it is being read
    bool open = true, last_blank = false;
    int  indent = 0;                  // an item's: the column what is in it starts at; a fence's own
    int  fence = 0, html = 0;
};

struct Ref { std::string dest, title; int line = 0; };

struct Tree {
    std::unique_ptr<Node>      root;
    std::map<std::string, Ref> refs;     // by their names, folded as the specification has it
    std::vector<Node*>         notes;    // footnotes, in the order they are first meant
    std::string                front;    // front matter (YAML), without its rules; "" for none
};

struct Options { bool github = true; };

/// Nothing is in more than this many others: past it marks are letters (a file of a million ">" must not end the editor).
inline constexpr int kDeepest = 100;

[[nodiscard]] Tree read(std::string_view text, Options opts = {});

/// The spans of `text`; `notes`: the names of the footnotes there are.
[[nodiscard]] std::list<Inline> inlines(std::string_view text, const Tree& t, const std::map<std::string, Node*>& notes, Options opts);
/// [name]: where "title" at the start of `text`: how long it is, 0 for none; its parts into `name` and `ref`.
[[nodiscard]] std::size_t definition(std::string_view text, std::string& name, Ref& ref);
/// The words of `spans`, without their marks.
[[nodiscard]] std::string plain(const std::list<Inline>& spans);
/// The character :name: stands for, "" for none.
[[nodiscard]] std::string_view emoji(std::string_view name);

/// A tree as HTML. `figure`: what draws maths and a diagram ("" leaves it as text).
struct HtmlOptions {
    bool raw = true;                  // HTML in the text is passed on
    bool ids = false;                 // headings can be linked to
    std::function<std::string(const Inline&)> math;
    std::function<std::string(const Node&)>   block;   // a code or math block of the caller's own making
    std::function<std::string(std::string_view)> picture;   // what a picture's address becomes, ready to stand in quotes
};
[[nodiscard]] std::string escaped(std::string_view s);
[[nodiscard]] std::string address_of(std::string_view s);
[[nodiscard]] std::string html(const Tree& t, const HtmlOptions& o = {});

} // namespace eemacs::core::markdown::tree
