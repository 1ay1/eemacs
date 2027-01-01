#pragma once
// What the kinds of diagram share: the text as statements, labels measured and
// wrapped, a canvas that writes SVG, and the layered layout. Private to core.

#include <eemacs/core/figure.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace eemacs::core::diagram {

// A diagram is drawn again at every key typed in it: past these it is not drawn.
inline constexpr int kMostNodes = 1500, kMostEdges = 2500, kMostGroups = 200;

template <class T> [[nodiscard]] int len(const T& v) noexcept { return static_cast<int>(v.size()); }

// ── geometry ────────────────────────────────────────────────────────────────

struct Pt { double x = 0, y = 0; };
struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] double right() const noexcept { return x + w; }
    [[nodiscard]] double bottom() const noexcept { return y + h; }
    [[nodiscard]] double cx() const noexcept { return x + w / 2; }
    [[nodiscard]] double cy() const noexcept { return y + h / 2; }
    [[nodiscard]] Box grown(double by) const noexcept { return {x - by, y - by, w + 2 * by, h + 2 * by}; }
    [[nodiscard]] bool meets(const Box& o) const noexcept { return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom(); }
    void take(const Box& o) noexcept;      // grow to hold it
};
[[nodiscard]] inline Box round_pt(Pt c, double w, double h) noexcept { return {c.x - w / 2, c.y - h / 2, w, h}; }

// ── the source ──────────────────────────────────────────────────────────────

struct Line { std::string text; int no = 0; int indent = 0; };
struct Source {
    std::string kind, head;                // the first word, and what follows it on its line
    std::string title;                     // from the front matter
    std::vector<Line> lines;               // the rest, trimmed, without comments and blank lines
};

[[nodiscard]] std::string_view trim(std::string_view s) noexcept;
[[nodiscard]] std::string lower(std::string_view s);
[[nodiscard]] std::string unquote(std::string_view s);
/// `s` after the word `w` and a space (or the end); nothing when it starts otherwise.
[[nodiscard]] std::optional<std::string_view> after_word(std::string_view s, std::string_view w) noexcept;
[[nodiscard]] std::vector<std::string> split(std::string_view s, char at);   // trimmed; not inside quotes
[[nodiscard]] std::optional<double> number(std::string_view s) noexcept;     // the whole of it

/// The first line that could not be read, in words.
struct Problem {
    std::string text;
    void at(const Line& l) { at(l.no, l.text); }
    void at(int no, std::string_view line);
    void say(std::string s) { if (text.empty()) text = std::move(s); }
};

// ── colours ─────────────────────────────────────────────────────────────────

struct Rgb { double r = 0, g = 0, b = 0; };
[[nodiscard]] std::optional<Rgb> parse_colour(std::string_view s);
[[nodiscard]] std::string mix(std::string_view a, std::string_view b, double t);   // a at 0, b at 1
[[nodiscard]] double contrast(std::string_view a, std::string_view b);
/// The theme's ink, or black or white, whichever can be read on `fill`.
[[nodiscard]] std::string ink_on(std::string_view fill, const FigureStyle& st);
/// `tone`, moved towards the ink until it can be read on `ground`.
[[nodiscard]] std::string readable(std::string_view tone, std::string_view ground, const FigureStyle& st);

/// What `style`, `classDef` and `linkStyle` can say.
struct Css {
    std::string fill, stroke, color, dash;
    double width = 0;
    bool bold = false, italic = false;
    void read(std::string_view props);     // "fill:#f9f,stroke:#333,stroke-width:4px"
    void over(const Css& o);               // what `o` says wins
};

// ── text ────────────────────────────────────────────────────────────────────

struct Run { std::string text; bool bold = false, italic = false; };
struct Label {
    std::vector<std::vector<Run>> lines;
    double w = 0, h = 0, px = 14;
    [[nodiscard]] bool empty() const noexcept { return lines.empty(); }
};
[[nodiscard]] double text_width(const FigureStyle& st, std::string_view s, double px, bool bold = false);
/// Mermaid's text: <br>, \n, entities, <b> <i>, "`**markdown**`"; wrapped at `most` (0: not).
[[nodiscard]] Label label(const FigureStyle& st, std::string_view raw, double px, double most = 0, bool bold = false);
[[nodiscard]] std::string plain(std::string_view raw);   // entities and tags read, on one line
/// Cut to `most` pixels with an ellipsis.
[[nodiscard]] std::string fitted(const FigureStyle& st, std::string_view s, double px, double most, bool bold = false);

// ── the canvas ──────────────────────────────────────────────────────────────

enum class Anchor : std::uint8_t { start, middle, end };
struct Paint {
    std::string fill = "none", stroke = "none";
    double width = 1.2;
    std::string dash;
    double opacity = 1;
};
struct Ink { std::string colour; double px = 14; bool bold = false, italic = false, mono = false; Anchor anchor = Anchor::middle; };

/// Path data, built piece by piece.
class Path {
public:
    Path& move(Pt p) { return put('M', {p}); }
    Path& to(Pt p) { return put('L', {p}); }
    Path& curve(Pt a, Pt b, Pt p) { return put('C', {a, b, p}); }
    Path& arc(double rx, double ry, bool large, bool sweep, Pt p);
    Path& close() { d_ += 'Z'; return *this; }
    [[nodiscard]] const std::string& d() const noexcept { return d_; }
private:
    Path& put(char c, std::initializer_list<Pt> ps);
    std::string d_;
};

/// What stands at an edge's end.
enum class Mark : std::uint8_t { none, arrow, open, circle, cross, triangle, diamond, diamond_full, lollipop, half_top, half_bottom,
                                 one, zero_one, one_many, zero_many };
struct Stroke { std::string colour; double width = 1.4; std::string dash; Mark from = Mark::none, to = Mark::none; };

class Canvas {
public:
    enum Layer { under, groups, edges, nodes, over, kLayers };
    explicit Canvas(const FigureStyle& s);

    const FigureStyle& st;
    std::string edge_ink;                  // lines between boxes: a little stronger than borders
    std::string group_fill, group_line;
    std::vector<std::pair<Box, std::string>> grounds;   // the groups drawn, and their colours: what a tag may stand on

    Canvas& on(Layer l) noexcept { at_ = l; return *this; }
    void rect(const Box& b, double r, const Paint& p);
    void path(const std::string& d, const Paint& p, const Box& bounds);
    void poly(const std::vector<Pt>& pts, const Paint& p, bool closed = true);
    void circle(Pt c, double r, const Paint& p);
    void line(Pt a, Pt b, const Paint& p);
    /// One line, its middle at `at.y`; shown as it is.
    void text(Pt at, std::string_view s, const Ink& ink);
    void text(Pt centre, const Label& l, const std::string& colour, Anchor a = Anchor::middle, bool bold = false, bool italic = false);
    /// A label standing on a line: on a patch of what is under it.
    void tag(Pt centre, const Label& l, const std::string& colour = {});
    /// Cubic pieces, p0 c c p c c p ..., with their ends' marks.
    void edge(std::vector<Pt> curve, const Stroke& s);
    void mark(Mark m, Pt tip, Pt dir, const std::string& colour, double width);
    void grow(const Box& b) noexcept;
    [[nodiscard]] Figure finish(std::string_view title, double margin = 12);

private:
    void put(std::string_view s) { layers_[at_] += s; }
    void put(const Paint& p);
    std::string layers_[kLayers];
    Layer at_ = under;
    Box ink_{};
    bool any_ = false;
};

[[nodiscard]] std::string num(double v);
[[nodiscard]] std::string escape(std::string_view s);
[[nodiscard]] Figure failed(std::string why);

// ── the layered layout (diagram_layout.cpp) ─────────────────────────────────

enum class Dir : std::uint8_t { down, up, right, left };
[[nodiscard]] std::optional<Dir> direction(std::string_view s) noexcept;     // TB TD BT LR RL

/// What keeps to a node's side (a note): right or left of it, or below or above when the ranks go across.
struct Beside {
    double w = 0, h = 0;
    bool after = true;                     // right, or below
    Box box;                               // out
};
struct LayNode {
    double w = 0, h = 0;
    int group = -1;
    std::vector<Pt> outline;               // round its centre; empty: the rectangle
    Pt at;                                 // out: its centre
    std::vector<Beside> beside{};
    [[nodiscard]] Box box() const noexcept { return round_pt(at, w, h); }
};
struct LayEdge {
    int from = 0, to = 0;                  // a node, or a group when *_group
    bool from_group = false, to_group = false;
    int length = 1;                        // ranks it spans at least
    double lw = 0, lh = 0;                 // its label's size
    std::vector<Pt> curve;                 // out: cubic pieces; empty when it can't be drawn
    Pt label;                              // out
};
struct LayGroup {
    int parent = -1;
    double title_w = 0, title_h = 0;
    std::optional<Dir> dir;
    double pad = 16;
    Box box;                               // out
};
struct Graph {
    std::vector<LayNode> nodes;
    std::vector<LayEdge> edges;
    std::vector<LayGroup> groups;
    Dir dir = Dir::down;
    double node_gap = 36, rank_gap = 50;
    double stem = 11;                      // how far an edge runs straight out of a node: room for its mark
    [[nodiscard]] Box bounds() const noexcept;
};
/// Places everything. False: too tangled to be laid out in the time a key press has.
[[nodiscard]] bool lay_out(Graph& g);
/// Where a group's title goes: along its top, where no edge crosses it.
[[nodiscard]] Pt title_place(const Graph& g, int group);
/// A group's title, measured, and the room the layout keeps for it.
[[nodiscard]] Label group_title(const FigureStyle& st, std::string_view text, LayGroup& g);
void draw_group(Canvas& c, const Graph& g, int group, const Label& title, const Css& css);

// ── boxes and their styles (diagram_flow.cpp) ───────────────────────────────

/// The colours of a box that a diagram may have given its own: always with text that can be read.
struct BoxLook { std::string fill, line, ink; double width = 1.2; std::string dash; };
[[nodiscard]] BoxLook look_of(const Css& css, const FigureStyle& st);

/// The `classDef`, `class`, `cssClass` and `style` statements, and `a:::name`.
struct Styles {
    std::map<std::string, Css, std::less<>> classes, own;
    std::map<std::string, std::vector<std::string>, std::less<>> worn;
    /// Reads such a statement; false: it is something else. `class_word`: "class a,b name" is one too.
    [[nodiscard]] bool read(std::string_view line, bool class_word);
    /// "id:::name": takes the name off, and remembers it.
    [[nodiscard]] std::string take(std::string_view id);
    [[nodiscard]] Css of(std::string_view id, bool node = true) const;
};

/// Lines that say something about the page, not the drawing (click, link, accTitle ...).
[[nodiscard]] bool says_nothing(std::string_view line) noexcept;
/// The last line of the block that `accDescr {` opens at `i`; `i` when it opens none.
[[nodiscard]] std::size_t skip_description(const std::vector<Line>& ls, std::size_t i) noexcept;

/// A note: its text, and the paper it is on.
[[nodiscard]] Label note_label(const FigureStyle& st, std::string_view text);
[[nodiscard]] Beside note_size(const Label& l, bool after = true);
void draw_note(Canvas& c, const Box& b, const Label& l);
/// The notes at a node's side, each with a dotted line to it.
void draw_beside(Canvas& c, const LayNode& n, const std::vector<Label>& notes);
[[nodiscard]] Stroke note_line(const Canvas& c);

/// Finds room for the short texts at the ends of lines ("1", "0..*"), clear of boxes, lines and each other.
class EndLabels {
public:
    explicit EndLabels(const Graph& g);
    /// The middle of a text of this size at an end of `edge`, whose mark is `mark` long.
    [[nodiscard]] Pt place(int edge, bool at_start, double mark, double w, double h);
private:
    std::vector<Box> taken_, reach_;
    std::vector<std::vector<Pt>> lines_;
};

// ── the same in letters (diagram_letters.cpp) ───────────────────────────────

/// What a diagram of boxes and lines says: a kind that is given one fills it in, and draws nothing.
struct Sketch {
    enum class Shape : std::uint8_t { box, round, decision, twice, drum, start, stop, bar, bare, note };
    enum class Pen : std::uint8_t { solid, dotted, thick, hidden };
    struct Row { std::string text; bool rule = false, left = false, strong = false; };   // rule: a line across the box
    struct Node { std::vector<Row> rows; Shape shape = Shape::box; int group = -1; };
    struct Edge {
        int from = 0, to = 0;
        bool from_group = false, to_group = false;
        int length = 1;
        std::vector<std::string> text;
        std::string at_from, at_to;
        Mark a = Mark::none, b = Mark::none;
        Pen pen = Pen::solid;
    };
    struct Group { std::string title; int parent = -1; std::optional<Dir> dir; };
    Dir dir = Dir::down;
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<Group> groups;

    void take(const Graph& g);             // its groups, and which edge joins what; the nodes by their groups
    [[nodiscard]] static std::vector<std::string> lines(const Label& l);
    [[nodiscard]] static std::vector<Row> rows(const Label& l, bool strong = false, bool left = false);
};

/// What a sequence diagram says.
struct Talk {
    enum class What : std::uint8_t { message, note, open, part, close, on, off };
    struct Who { std::vector<std::string> name; int group = -1; bool created = false; };
    struct Act {
        What what = What::message;
        int a = -1, b = -1;
        std::vector<std::string> text;
        Mark from = Mark::none, to = Mark::none;
        bool dashed = false, on = false, off = false;
        int side = 0, creates = -1, destroys = -1;
    };
    struct Group { std::string title; int first = -1, last = -1; };
    std::vector<Who> who;
    std::vector<Act> acts;
    std::vector<std::string> frames;       // each one's kind: loop, alt ...; "" for a ground only
    std::vector<Group> groups;
};

/// What a pie or a Gantt chart says: named bars, each from one part of the whole to another (0 to 1).
struct Bars {
    enum class Look : std::uint8_t { plain, done, active, critical, point, heading };   // point: a moment; heading: a section's name
    struct Bar { std::string name; double from = 0, to = 0; std::string note; Look look = Look::plain; };
    std::vector<Bar> bars;
    std::string first, last;               // what is written under the two ends
};
/// A mindmap's branches, each after the one it grows on.
struct Twig { std::string text; int depth = 0; };

// ── the kinds ───────────────────────────────────────────────────────────────

[[nodiscard]] Figure draw_flow(const Source& s, const FigureStyle& st, Sketch* said = nullptr);
[[nodiscard]] Figure draw_sequence(const Source& s, const FigureStyle& st, Talk* said = nullptr);
[[nodiscard]] Figure draw_state(const Source& s, const FigureStyle& st, Sketch* said = nullptr);
[[nodiscard]] Figure draw_class(const Source& s, const FigureStyle& st, Sketch* said = nullptr);
[[nodiscard]] Figure draw_er(const Source& s, const FigureStyle& st, Sketch* said = nullptr);
[[nodiscard]] Figure draw_pie(const Source& s, const FigureStyle& st, Bars* said = nullptr);
[[nodiscard]] Figure draw_gantt(const Source& s, const FigureStyle& st, Bars* said = nullptr);
[[nodiscard]] Figure draw_mindmap(const Source& s, const FigureStyle& st, std::vector<Twig>* said = nullptr);
[[nodiscard]] Figure draw_timeline(const Source& s, const FigureStyle& st);
[[nodiscard]] Figure draw_git(const Source& s, const FigureStyle& st);
[[nodiscard]] Figure draw_quadrant(const Source& s, const FigureStyle& st);
[[nodiscard]] Figure draw_xychart(const Source& s, const FigureStyle& st);
[[nodiscard]] Figure draw_journey(const Source& s, const FigureStyle& st);
[[nodiscard]] Figure draw_packet(const Source& s, const FigureStyle& st);
[[nodiscard]] Figure draw_kanban(const Source& s, const FigureStyle& st);

/// The words of a diagram: its kind, and its lines without comments and front matter.
[[nodiscard]] Source read_source(std::string_view text);

} // namespace eemacs::core::diagram
