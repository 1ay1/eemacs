#include <eemacs/tui/widgets/frame/window_tree/window/text_area/gutter/gutter.hpp>

#include <algorithm>
#include <cstdlib>
#include <string>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

[[nodiscard]] int digits(int n) noexcept {
    int d = 1;
    while (n >= 10) { n /= 10; ++d; }
    return d;
}

struct MarkLook { std::string_view glyph; Face face; };

[[nodiscard]] constexpr MarkLook look(FringeMark m) noexcept {
    switch (m) {
        case FringeMark::added:      return {"\u258E", Face::fringe_added};      // ▎
        case FringeMark::modified:   return {"\u258E", Face::fringe_modified};
        case FringeMark::removed:    return {"\u2581", Face::fringe_removed};    // ▁
        case FringeMark::error:      return {"\u25CF", Face::fringe_error};      // ●
        case FringeMark::warning:    return {"\u25B2", Face::fringe_warning};    // ▲
        case FringeMark::breakpoint: return {"\u25C9", Face::fringe_breakpoint}; // ◉
    }
    return {" ", Face::default_};
}

/// Diagnostics outrank VCS marks when both land on a line.
[[nodiscard]] constexpr int rank(FringeMark m) noexcept {
    switch (m) {
        case FringeMark::breakpoint: return 5;
        case FringeMark::error:      return 4;
        case FringeMark::warning:    return 3;
        default:                     return 1;
    }
}

} // namespace

int Gutter::width() const noexcept {
    const int num = numbers == LineNumbers::off ? 0 : std::max(3, digits(std::max(1, total_lines)));
    return 1 /*fringe*/ + num + 1 /*gap*/;
}

Element Gutter::view() const {
    const int numw = width() - 2;
    std::vector<Element> lines;
    lines.reserve(static_cast<std::size_t>(rows));
    for (int r = 0; r < rows; ++r) {
        const int li = first_line + r;
        Runs row;
        if (li >= total_lines) {
            row.pad(width());
            lines.push_back(std::move(row).element());
            continue;
        }
        const FringeAt* best = nullptr;
        for (const auto& f : fringe)
            if (f.line == li && (!best || rank(f.mark) > rank(best->mark))) best = &f;
        if (best) {
            const auto l = look(best->mark);
            row.add(l.glyph, l.face);
        } else {
            row.pad(1);
        }

        if (numw > 0) {
            const bool cur = li == current_line;
            const int shown = numbers == LineNumbers::relative && !cur
                                  ? std::abs(li - current_line) : li + 1;
            const std::string s = std::to_string(shown);
            const Face f = cur && active ? Face::line_number_current : Face::line_number;
            row.pad(numw - static_cast<int>(s.size())).add(s, f);
        }
        row.pad(1);
        lines.push_back(std::move(row).element());
    }
    using namespace maya::dsl;
    return (v(std::move(lines)) | maya::dsl::width(width()) | region(target::Gutter{window})).build();
}

} // namespace eemacs::tui
