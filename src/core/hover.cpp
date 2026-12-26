#include <eemacs/core/hover.hpp>

#include <array>
#include <cctype>
#include <cstdint>

namespace eemacs::core {

namespace {

enum class For : std::uint8_t { both, gui, tui };
struct Doc { std::string_view word; For where; std::string_view signature, body; };

constexpr auto kDocs = std::to_array<Doc>({
    // ── the GUI's sample (gui/src/text_area/text_area.cpp) ──────────────────────
    {"TextArea", For::gui, "struct TextArea", "The body of a window: gutter, text and scroll bar."},
    {"view", For::gui, "Node TextArea::view(const Ctx& c) const", "Build the window body. Only the visible rows are built, so the cost doesn't grow with the file."},
    {"pos_at", For::gui, "static Pos TextArea::pos_at(const Text& t, const ScrollState& s, Vec2 local) noexcept", "The buffer position under a point in the text area."},
    {"syntax_at", For::gui, "Syn syntax_at(const std::vector<SynSpan>& spans, std::size_t b) noexcept", "The syntax class of the span covering byte b."},
    {"SynSpan", For::gui, "struct SynSpan { std::uint32_t beg, len; Syn syn; }", "A syntax class over a run of bytes on one line."},
    {"Syn", For::gui, "enum class Syn : std::uint8_t", "Syntax classes (keyword, type, string, comment...), each drawn in its own face."},
    {"Node", For::gui, "class mayag::Node", "One element of the widget tree: layout, style and children."},
    {"Ctx", For::gui, "struct mayag::Ctx", "What a view can ask the frame for: fonts, size, theme, overlays."},
    {"Text", For::gui, "struct Text", "A buffer's lines with their syntax spans, shared between windows."},
    {"ScrollState", For::gui, "struct mayag::ScrollState", "A scroll position kept in the model: offset, viewport and content size."},
    {"Vec2", For::gui, "struct mayag::Vec2 { float x, y; }", "A point or size in logical pixels."},
    {"line_runs", For::gui, "Node line_runs(const Text& t, int li, const Look& l)", "One line of text as styled runs: syntax faces, selection, matches."},
    {"scroll_node", For::gui, "Node scroll_node(std::vector<Node> rows, const ScrollState& s)", "Lay rows out in a scrolling viewport."},
    {"first", For::gui, "const int first", "The first line drawn: the scroll offset divided by the line height."},
    {"last", For::gui, "const int last", "One past the last line drawn (plus two for smooth scrolling)."},
    {"layers", For::gui, "std::vector<Node> layers", "The visible lines, built top to bottom."},
    {"look", For::gui, "Look TextArea::look", "The frame's measured metrics: line height, cell width, type sizes."},
    {"line_h", For::gui, "float Look::line_h", "The height of one buffer line, in pixels."},
    {"cell_w", For::gui, "float Look::cell_w", "The width of one monospace cell, measured from the real font."},
    {"floor", For::gui, "std::floor(float x)", "The largest whole number not greater than x."},
    {"ceil", For::gui, "std::ceil(float x)", "The smallest whole number not less than x."},

    // ── the terminal's sample (tui/src/.../text_area.cpp) ───────────────────────
    {"TextArea", For::tui, "struct TextArea : widget", "The body of a window: gutter, text and scroll bar, one cell per character."},
    {"view", For::tui, "Element TextArea::view() const", "Build the window body; it sizes itself to the cells it is given."},
    {"render", For::tui, "Element TextArea::render(int w, int rows) const", "Draw the visible rows only, so the cost doesn't grow with the file."},
    {"pos_at", For::tui, "static Pos TextArea::pos_at(const Text& t, int top, int hscroll, Cell local) noexcept", "The buffer position under a cell of the text area."},
    {"syntax_at", For::tui, "Face syntax_at(const std::vector<FaceSpan>& spans, std::size_t b) noexcept", "The face of the syntax span covering byte b."},
    {"FaceSpan", For::tui, "struct FaceSpan { std::uint32_t beg, len; Face face; }", "A face over a run of bytes on one line."},
    {"Face", For::tui, "enum class Face : std::uint8_t", "Named faces (keyword, string, region...), each resolved against the theme."},
    {"Element", For::tui, "class maya::Element", "One piece of a terminal layout: text runs, boxes and their children."},
    {"Text", For::tui, "struct Text", "A buffer's lines with their faces, shared between windows."},
    {"Gutter", For::tui, "struct Gutter : widget", "Line numbers and the change fringe at a window's left edge."},
    {"ScrollBar", For::tui, "struct ScrollBar : widget", "The one-column scroll bar at a window's right edge."},
    {"Pos", For::tui, "struct Pos { int line, col; }", "A buffer position: line and code-point column, both from 0."},
    {"Cell", For::tui, "struct Cell { int x, y; }", "A terminal cell, in columns and rows."},
    {"col_at_display", For::tui, "int col_at_display(std::string_view s, int hscroll, int x) noexcept", "The column drawn at screen cell x, counting wide characters as two."},
    {"StyledLine", For::tui, "concept StyledLine", "Anything that can take styled text and report its width."},
    {"kTabWidth", For::tui, "constexpr int kTabWidth = 8", "Columns per tab stop."},
    {"component", For::tui, "Element maya::dsl::component(F render)", "A layout piece that draws itself once it knows its size."},
    {"tw", For::tui, "const int tw", "The text's width in cells: the window minus the gutter and scroll bar."},
    {"rows", For::tui, "int rows", "How many lines the window shows."},

    // ── the standard library, in either sample ──────────────────────────────────
    {"upper_bound", For::both, "std::ranges::upper_bound(range, value, comp, proj)", "The first element greater than value, in a sorted range."},
    {"clamp", For::both, "std::clamp(const T& v, const T& lo, const T& hi)", "v, kept between lo and hi."},
    {"max", For::both, "std::max(const T& a, const T& b)", "The larger of a and b."},
    {"min", For::both, "std::min(const T& a, const T& b)", "The smaller of a and b."},
    {"vector", For::both, "class std::vector<T>", "A growable array."},
    {"reserve", For::both, "void std::vector<T>::reserve(size_type n)", "Make room for n elements up front, so pushing them doesn't reallocate."},
    {"push_back", For::both, "void std::vector<T>::push_back(T value)", "Append an element."},
    {"col_count", For::both, "int col_count(std::string_view s) noexcept", "How many columns a line takes (code points, tabs expanded)."},
});

[[nodiscard]] bool word_byte(unsigned char c) noexcept { return std::isalnum(c) || c == '_'; }

} // namespace

std::optional<SymbolDoc> symbol_doc(std::string_view word, Frontend f) noexcept {
    const For mine = f == Frontend::gui ? For::gui : For::tui;
    for (const auto& d : kDocs)
        if (d.word == word && (d.where == For::both || d.where == mine)) return SymbolDoc{d.signature, d.body};
    return std::nullopt;
}

std::optional<WordSpan> word_at_col(std::string_view line, int col) noexcept {
    // code points → byte offsets (continuation bytes don't start a column)
    std::size_t b = 0;
    for (int c = 0; b < line.size() && c < col; ++c) {
        ++b;
        while (b < line.size() && (static_cast<unsigned char>(line[b]) & 0xC0) == 0x80) ++b;
    }
    if (col < 0 || b >= line.size() || !word_byte(static_cast<unsigned char>(line[b]))) return std::nullopt;
    // identifier characters are ASCII, so columns and bytes agree inside a word
    std::size_t a = b, e = b;
    while (a > 0 && word_byte(static_cast<unsigned char>(line[a - 1]))) --a;
    while (e < line.size() && word_byte(static_cast<unsigned char>(line[e]))) ++e;
    return WordSpan{col - static_cast<int>(b - a), col + static_cast<int>(e - b)};
}

std::string_view hover_footer(bool problem, bool beginner) noexcept {
    if (problem) return beginner ? "Problems also show in the status bar" : "flymake \u00B7 M-x flymake-show-buffer-diagnostics";
    return beginner ? "" : "eldoc";
}

} // namespace eemacs::core
