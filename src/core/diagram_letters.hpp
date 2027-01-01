#pragma once
// A sheet of cells to draw a diagram on in letters. Private to core.

#include "diagram_kit.hpp"

#include <algorithm>

namespace eemacs::core::diagram {

using Tone = Letters::Tone;
using Wide = std::function<int(std::string_view)>;

/// A rectangle of cells; `x1` and `y1` are its last ones.
struct Cells {
    int x = 0, y = 0, x1 = -1, y1 = -1;
    [[nodiscard]] int cx() const noexcept { return (x + x1) / 2; }
    [[nodiscard]] int cy() const noexcept { return (y + y1) / 2; }
    [[nodiscard]] bool has(int px, int py) const noexcept { return px >= x && px <= x1 && py >= y && py <= y1; }
};

/// The six pieces of a frame, and its lines.
struct Frame6 { std::string_view tl, tr, bl, br, across, down; };
inline constexpr Frame6 kSquare{"┌", "┐", "└", "┘", "─", "│"}, kRound{"╭", "╮", "╰", "╯", "─", "│"}, kPointed{"╱", "╲", "╲", "╱", "─", "│"}, kTwice{"╔", "╗", "╚", "╝", "═", "║"};

class Sheet {
public:
    Sheet(int w, int h, const Wide& wide) : w_(w), h_(h), wide_(wide), cells_(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {}
    [[nodiscard]] int width() const noexcept { return w_; }
    [[nodiscard]] int height() const noexcept { return h_; }
    [[nodiscard]] bool in(int x, int y) const noexcept { return x >= 0 && y >= 0 && x < w_ && y < h_; }
    [[nodiscard]] std::string_view at(int x, int y) const { return in(x, y) ? std::string_view(cell(x, y).g) : std::string_view(); }
    [[nodiscard]] Tone tone(int x, int y) const { return in(x, y) ? cell(x, y).t : Tone::space; }

    void put(int x, int y, std::string_view s, Tone t);      // one or more letters
    void box(const Cells& b, const Frame6& f, Tone t);
    /// Each line of `text` in the middle of the columns from `x` to `x1`.
    void centred(int x, int x1, int y, const std::vector<std::string>& text, Tone t);
    /// What was drawn, without the empty room round it.
    [[nodiscard]] Letters done() const;

private:
    struct Cell { std::string g; Tone t = Tone::space; bool tail = false; };   // tail: the second half of a wide letter
    [[nodiscard]] const Cell& cell(int x, int y) const { return cells_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x)]; }
    [[nodiscard]] Cell& cell(int x, int y) { return cells_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x)]; }
    int w_, h_;
    const Wide& wide_;
    std::vector<Cell> cells_;
};

[[nodiscard]] int widest(const std::vector<std::string>& text, const Wide& wide);

/// The words of a sequence diagram on a sheet. Not ok() when it is wider than `most`.
[[nodiscard]] Letters letters_of(const Talk& t, int most, const Wide& wide);
[[nodiscard]] Letters letters_of(const Bars& b, int most, const Wide& wide);
[[nodiscard]] Letters letters_of(const std::vector<Twig>& t, int most, const Wide& wide);
/// `room`: how far apart, 1 at the closest. `effort`: the steps it may take, what is left of them after.
/// `lost`: out, the lines and texts that found no place.
[[nodiscard]] Letters letters_of(const Sketch& s, int most, const Wide& wide, double room, long& effort, int& lost);

} // namespace eemacs::core::diagram
