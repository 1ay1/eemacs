#include <eemacs/tui/widgets/frame/popup/transient/transient.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

Extent Transient::extent() const noexcept {
    std::size_t tallest = 0;
    for (const auto& g : groups) tallest = std::max(tallest, g.suffixes.size());
    return {width, static_cast<int>(tallest) + 5};   // rule + heading + rows + gap + hint
}

Element Transient::view() const {
    using namespace maya::dsl;
    const maya::Style bg = style(Face::popup);
    std::vector<Element> lines;
    {
        Runs rule(bg + Face::popup_border);
        rule.add(std::string(glyph::hbar) + std::string(glyph::hbar) + " ");
        rule.add(title, bg + Face::popup_title).add(" ");
        std::string bar;
        for (int c = rule.width(); c < width; ++c) bar += glyph::hbar;
        rule.add(bar);
        lines.push_back(std::move(rule).element());
    }

    std::vector<Element> cols;
    cols.push_back(Runs(bg).pad(1).element());
    std::uint16_t idx = 0;
    for (const auto& g : groups) {
        int key_w = 0, col_w = width_of(g.heading);
        for (const auto& s : g.suffixes) key_w = std::max(key_w, width_of(s.key));
        for (const auto& s : g.suffixes)
            col_w = std::max(col_w, key_w + 1 + width_of(s.description));
        std::vector<Element> rows;
        rows.push_back(Runs(bg).add(g.heading, Face::transient_heading).pad_to(col_w).element());
        for (const auto& s : g.suffixes) {
            const Target t = target::TransientSuffix{idx++};
            const maya::Style base = ix.hot(t) ? style(Face::popup_selected) : bg;
            Runs r(base);
            r.add(s.key, Face::transient_key).pad(key_w - width_of(s.key) + 1);
            const Face df = !s.argument ? Face::default_
                          : *s.argument ? Face::transient_arg_on : Face::transient_arg_off;
            r.add(s.description, df);
            r.pad_to(col_w);
            rows.push_back(chip(std::move(r), t));
        }
        cols.push_back(v(std::move(rows)).build());
        cols.push_back(Runs(bg).pad(4).element());
    }
    cols.push_back(spacer());
    lines.push_back(h(std::move(cols)).build());
    lines.push_back(Runs(bg).pad(width).element());
    {
        Runs hint(bg);
        hint.pad(1).add("C-g", Face::transient_key).add(" quit   ", Face::popup_annotation);
        hint.add("C-t", Face::transient_key).add(" show common commands", Face::popup_annotation);
        hint.pad_to(width);
        lines.push_back(std::move(hint).element());
    }
    return maya::detail::vstack().bg(bg_of(Face::popup))(std::move(lines));
}

} // namespace eemacs::tui
