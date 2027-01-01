#pragma once
// eemacs::core — what the parts of the maths typesetter share. The text becomes
// a tree (math_parse.cpp, with the names of math_symbols.cpp), the tree becomes
// ink at places (math_layout.cpp, by TeX's rules and the font's numbers), and
// the ink becomes an SVG (math.cpp).
//
// Lengths are thousandths of an em, as in the font; y goes up.

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core::math {

/// What is too much: a formula is a line or a page, not a book, and one that is
/// broken or hostile must still come back at once.
inline constexpr std::size_t kMaxSource = 32 * 1024;    // bytes read
inline constexpr int         kMaxExpanded = 60'000;     // tokens the macros may add
inline constexpr int         kMaxDepth = 90;            // groups in groups
inline constexpr int         kMaxInk = 20'000;          // glyphs and rules drawn
inline constexpr float       kMaxLength = 60'000;       // a \hspace, a \rule

// ── the font (math_glyphs.inc, held by math_layout.cpp) ─────────────────────

struct Glyph {
    std::uint32_t code;   // 0: a form of another one
    std::int16_t  advance, left, bottom, right, top, italic, accent;
    const char*   path;
};
inline constexpr int kNoAccent = 9999;

[[nodiscard]] const Glyph& glyph(int i) noexcept;
[[nodiscard]] int glyph_of(char32_t code) noexcept;    // -1: the font has none
[[nodiscard]] int roundhand(int glyph) noexcept;       // \mathscr's form of a \mathcal letter
[[nodiscard]] int small_form(int glyph) noexcept;      // \varnothing, \smallsetminus
/// The letter and the accent (a combining one) `code` is made of; {0, 0} when it isn't.
struct Pair { char32_t letter = 0, accent = 0; };
[[nodiscard]] Pair composed(char32_t code) noexcept;
[[nodiscard]] char32_t struck(char32_t code) noexcept; // \not of it as one sign; 0: there is none

// ── names (math_symbols.cpp) ────────────────────────────────────────────────

/// TeX's classes of atom, which say how far apart two of them stand.
enum class Atom : std::uint8_t { ord, op, bin, rel, open, close, punct, inner, none };

struct Symbol { char32_t code = 0; Atom atom = Atom::ord; };
[[nodiscard]] const Symbol* symbol(std::string_view name) noexcept;   // without its backslash
[[nodiscard]] Atom atom_of(char32_t code) noexcept;                   // of a character typed as itself

/// A command that is short for others: its arguments' number and what it stands for.
struct Short { int args = 0; std::string_view body; };
[[nodiscard]] const Short* shorthand(std::string_view name) noexcept;

/// The letters asked for by \mathbb, \textbf ...
enum class Family : std::uint8_t { roman, sans, mono, blackboard, calligraphic, script, fraktur };
struct Face {
    Family family = Family::roman;
    bool   given = false;    // false: maths' own (letters slanted, digits not)
    bool   bold = false, italic = false;
};
[[nodiscard]] char32_t styled(char32_t code, Face face) noexcept;

/// "#rrggbb" of a colour's name or of #rgb, rrggbb; -1: not a colour.
[[nodiscard]] int colour_of(std::string_view name, std::string_view model = {}) noexcept;

// ── the tree ────────────────────────────────────────────────────────────────

enum class Kind : std::uint8_t {
    list,      // kids in a row, spaced by their classes
    text,      // kids in a row, as they come
    symbol,    // glyph; big: an operator that grows
    space,     // x wide
    style,     // from here to the end of the list: n = 0 display .. 3 scriptscript
    size,      // from here to the end of the list: x times the size
    scripts,   // kids: base, below, above (has_sub, has_sup)
    fraction,  // kids: above, below; x = the bar (-1: the usual one), code, code2 = around it, n = a style or -1; flag: \cfrac
    root,      // kids: body, degree (flag: it has one)
    fenced,    // kids: lists and the `fence`s between them; code, code2 = left, right
    fence,     // code; x = its height, 0: that of what stands around it
    accent,    // kids: body; code; flag: as wide as it
    line,      // kids: body; flag: under it
    brace,     // kids: body; code, stretched over it; flag: under it
    arrow,     // kids: above, below; code
    stack,     // kids: base, above, below
    framed,    // kids: body; n = Frame bits; colour2 = its ground
    phantom,   // kids: body; n: 1 no ink, 2 no width, 4 no height, 8 no depth
    lap,       // kids: body, of no width; n: -1 to the left, 0 both ways, 1 to the right
    raised,    // kids: body; x up
    rule,      // x wide, y high, z up
    negated,   // kids: body, with a slash through it
    choice,    // kids: one for each style
    table,     // table
    missing,   // a character the font has not: a box
};
enum Frame : int { kBox = 1, kCancel = 2, kBackCancel = 4, kStrike = 8, kGround = 16 };

enum class Limits : std::uint8_t { beside, display, always };

struct Table;
struct Node {
    Kind   kind = Kind::list;
    Atom   atom = Atom::ord;
    Limits limits = Limits::beside;
    bool   big = false, bold = false, flag = false, has_sub = false, has_sup = false;
    int    glyph = -1, n = 0;
    int    colour = -1, colour2 = -1;   // 0xrrggbb; -1: the text's
    char32_t code = 0, code2 = 0;
    float  x = 0, y = 0, z = 0;
    std::vector<Node> kids;
    std::unique_ptr<Table> table;
};

struct Column {
    char  align = 'c';
    float before = 0;        // the space between it and the last one
    int   lines = 0;         // rules before it
    bool  dashed = false;
};
struct Row {
    std::vector<Node> cells;
    float gap = 0;           // \\[2pt]
    int   lines = 0;         // \hline above it
    bool  dashed = false;
    std::vector<Node> tag;   // none or one
};
struct Table {
    std::vector<Column> columns;   // of the columns said; the last one is only rules and space
    std::vector<Row>    rows;
    char32_t left = 0, right = 0;
    int   level = 1;               // the cells' style
    float stretch = 1, jot = 0;
};

/// The formula read: never fails, says what it could not read in `error`.
struct Parsed { Node root; std::vector<Node> tag; std::string error; };
[[nodiscard]] Parsed parse(std::string_view tex, float px);

// ── ink ─────────────────────────────────────────────────────────────────────

struct Ink {
    enum What : std::uint8_t { letter, rect, stroke } what = letter;
    bool  bold = false;
    bool  joined = false;      // the next piece of the sign before it: one shape, so no seam shows
    int   glyph = -1, colour = -1;
    float x = 0, y = 0;        // the glyph's origin, the rect's lower left corner, the stroke's start
    float a = 0, b = 0;        // the rect's size, the stroke's reach
    float scale = 1;           // the glyph's; the stroke's thickness
    float wide = 1, tall = 1;  // a plain bar in a joined sign, stretched to fill its place
};
struct Box {
    float w = 0, h = 0, d = 0;
    float italic = 0;          // how much further a letter's top reaches: not in w yet
    float back = 0;            // how much nearer an integral's lower limit stands
    int   glyph = -1;          // the one letter this is
    std::vector<Ink> ink;
};
struct Laid { Box box; bool cut = false; };   // cut: there was too much of it
[[nodiscard]] Laid lay_out(const Parsed& formula, bool display, float px);

} // namespace eemacs::core::math
