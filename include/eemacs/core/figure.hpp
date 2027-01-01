#pragma once
// eemacs::core — what a document draws that is not text: a formula, a
// diagram. Each is laid out here, with no window and no font engine, and
// comes out as an SVG and its size, which a frontend draws as a picture
// (sharp at any scale) and an exported page holds as it is.

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace eemacs::core {

struct Figure {
    std::string svg;               // a whole <svg> with width, height and viewBox; "" when there is nothing to draw
    float       w = 0, h = 0;      // its size, in the pixels it was asked for in
    float       baseline = 0;      // from its top to the line text beside it stands on (a formula's)
    std::string error;             // what could not be read, in a few plain words; "" when all of it was
    [[nodiscard]] bool ok() const noexcept { return !svg.empty(); }
};

/// The colours ("#rrggbb") and letters a diagram is drawn in: the theme's.
struct FigureStyle {
    std::string ink = "#1f2328", dim = "#59636e", line = "#8c959f", ground = "#ffffff";
    std::string fill = "#f6f8fa";                   // inside a box
    std::string accent = "#0969da";
    std::array<std::string, 8> tones{"#0969da", "#1a7f37", "#9a6700", "#cf222e", "#8250df", "#bf3989", "#0a7ea4", "#bc4c00"};
    std::string font = "sans-serif", mono = "monospace";   // CSS families
    float       px = 14;                            // the text's size
    /// How wide `text` is at `px` pixels; empty: guessed from its letters.
    std::function<float(std::string_view text, float px, bool bold)> measure;
};

/// TeX's maths as GitHub, KaTeX and MathJax read it: what stands between
/// `$` and `$`, or on lines of its own (`display`). What is not known is drawn
/// as it is written, and `error` says so; it never fails to draw something.
[[nodiscard]] Figure math_figure(std::string_view tex, bool display, float px, std::string_view ink);

/// A Mermaid diagram (what a ```mermaid fence holds). A kind that is not known,
/// or a text that can't be read, is not ok(): the caller shows the text.
[[nodiscard]] Figure diagram_figure(std::string_view source, const FigureStyle& style);

/// A diagram drawn in letters and box-drawing lines, for a terminal.
struct Letters {
    enum class Tone : std::uint8_t { space, line, box, group, text, strong, label, mark };
    struct Piece { std::string text; Tone tone = Tone::space; };
    std::vector<std::vector<Piece>> rows;
    int         w = 0;             // cells across
    std::string title, error;
    [[nodiscard]] bool ok() const noexcept { return !rows.empty(); }
};

/// The Mermaid diagram `source` in at most `width` cells across: flowcharts, state, class, entity
/// and sequence diagrams. Not ok() when it is of another kind, or doesn't fit. `cells` says how
/// wide a text is; empty: a cell for each letter.
[[nodiscard]] Letters diagram_letters(std::string_view source, int width, const std::function<int(std::string_view)>& cells = {});

} // namespace eemacs::core
