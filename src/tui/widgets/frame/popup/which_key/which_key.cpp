#include <eemacs/tui/widgets/frame/popup/which_key/which_key.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {
constexpr int kGap = 3;
}

WhichKey::Grid WhichKey::grid() const noexcept {
    int key_w = 0, desc_w = 0;
    for (const auto& b : bindings) {
        key_w = std::max(key_w, width_of(b.key));
        desc_w = std::max(desc_w, width_of(b.description) + (b.prefix ? 1 : 0));
    }
    const int cell = key_w + 3 /* " → " */ + std::min(desc_w, 28) + kGap;
    const int inner = std::max(1, width - 2);
    const int cols = std::max(1, inner / std::max(1, cell));
    const int n = static_cast<int>(bindings.size());
    return {cols, (n + cols - 1) / cols, cell};
}

Extent WhichKey::extent() const noexcept {
    return {width, grid().rows + 2};   // title rule + rows + bottom pad
}

Element WhichKey::view() const {
    using namespace maya::dsl;
    const Grid g = grid();
    const maya::Style bg = style(Face::popup);
    int key_w = 0;
    for (const auto& b : bindings) key_w = std::max(key_w, width_of(b.key));

    std::vector<Element> lines;
    {   // ── C-x ───────────────
        Runs rule(bg + Face::popup_border);
        rule.add(std::string(glyph::hbar) + std::string(glyph::hbar) + " ");
        rule.add(prefix, bg + Face::popup_title).add(" ");
        rule.add(std::to_string(bindings.size()) + " keys ", bg + Face::popup_annotation);
        std::string bar;
        for (int c = rule.width(); c < width; ++c) bar += glyph::hbar;
        rule.add(bar);
        lines.push_back(std::move(rule).element());
    }
    // column-major, like which-key
    for (int r = 0; r < g.rows; ++r) {
        std::vector<Element> cells;
        cells.push_back(Runs(bg).pad(1).element());
        for (int c = 0; c < g.cols; ++c) {
            const int i = c * g.rows + r;
            if (i >= static_cast<int>(bindings.size())) break;
            const auto& b = bindings[static_cast<std::size_t>(i)];
            const Target t = target::WhichKeyEntry{static_cast<std::uint16_t>(i)};
            const maya::Style base = ix.hot(t) ? style(Face::popup_selected) : bg;
            Runs cell(base);
            cell.pad(key_w - width_of(b.key)).add(b.key, Face::which_key_key);
            cell.add(" ").add(glyph::arrow_right, Face::which_key_separator).add(" ");
            if (b.prefix) cell.add("+", Face::which_key_group);
            cell.add(ellipsize(b.description, 28), b.prefix ? Face::which_key_group : Face::which_key_command);
            cell.pad_to(g.cell - kGap + 1);
            cells.push_back(chip(std::move(cell), t));
            cells.push_back(Runs(bg).pad(kGap - 1).element());
        }
        cells.push_back(spacer());
        lines.push_back(h(std::move(cells)).build());
    }
    lines.push_back(Runs(bg).pad(width).element());
    return maya::detail::vstack().bg(bg_of(Face::popup))(std::move(lines));
}

} // namespace eemacs::tui
