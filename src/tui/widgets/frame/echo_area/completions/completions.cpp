#include <eemacs/tui/widgets/frame/echo_area/completions/completions.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

struct Row {
    int  candidate;   // -1 ⇒ group title
    std::string_view title;
};

/// The visible rows: candidates from `offset`, with a group title
/// inserted wherever the group changes (and at the top), capped at `rows`:
/// the titles scroll away before the selected candidate would.
[[nodiscard]] std::vector<Row> layout(const Completions& c) {
    std::vector<Row> out;
    const int n = static_cast<int>(c.candidates.size());
    const std::string* prev = nullptr;
    for (int i = std::max(0, c.offset); i < n && (static_cast<int>(out.size()) < c.rows || i <= c.selected); ++i) {
        const auto& g = c.candidates[static_cast<std::size_t>(i)].group;
        if (g && (!prev || *prev != *g)) {
            if (static_cast<int>(out.size()) + 1 >= c.rows && i > c.selected) break;
            out.push_back({-1, *g});
        }
        prev = g ? &*g : nullptr;
        out.push_back({i, {}});
    }
    if (const int over = static_cast<int>(out.size()) - c.rows; over > 0) out.erase(out.begin(), out.begin() + over);
    return out;
}

} // namespace

int Completions::height() const noexcept {
    return std::max(1, static_cast<int>(layout(*this).size()));
}

Element Completions::view() const {
    return sized([self = *this](int w, int) { return self.render(w); }, height());
}

Element Completions::render(int w) const {
    using namespace maya::dsl;
    const auto rows_ = layout(*this);
    const int n = static_cast<int>(candidates.size());

    // marginalia: annotations start in one column, after the widest text shown; long ones
    // leave the text 3/5 of the width, short ones ("line 12") all they don't need
    int text_w = 0, side_w = 0;
    for (const auto& r : rows_) {
        if (r.candidate < 0) continue;
        const auto& c = candidates[static_cast<std::size_t>(r.candidate)];
        text_w = std::max(text_w, width_of(c.text));
        side_w = std::max(side_w, (c.annotation.empty() ? 0 : width_of(c.annotation) + 2) + (c.keys.empty() ? 0 : width_of(c.keys) + 3));
    }
    const int ann_col = std::clamp(text_w + 6, 16, std::max({16, w * 3 / 5, w - side_w - 3}));

    // scroll indicator: a slim bar in the right-most column
    const bool scrollable = n > rows;
    const int bar_len = scrollable ? std::max(1, rows * rows / std::max(1, n)) : 0;
    const int bar_beg = scrollable ? (rows - bar_len) * offset / std::max(1, n - rows) : 0;

    std::vector<Element> lines;
    int ri = 0;
    for (const auto& r : rows_) {
        const bool bar = scrollable && ri >= bar_beg && ri < bar_beg + bar_len;
        ++ri;
        if (r.candidate < 0) {
            Runs t;
            t.add(" ").add(r.title, Face::completions_group);
            t.pad_to(w - 1);
            t.add(bar ? "\u2590" : " ", Face::scroll_bar_thumb);
            lines.push_back(std::move(t).element());
            continue;
        }
        const auto i = r.candidate;
        const auto& c = candidates[static_cast<std::size_t>(i)];
        const Target tgt = target::Candidate{static_cast<std::uint16_t>(i)};
        const bool sel = i == selected;
        const maya::Style base = sel ? style(Face::completions_current)
                                 : ix.hot(tgt) ? style(Face::completions_hot) : maya::Style{};
        Runs t(base);
        t.add(sel ? glyph::left_half : " ", Face::completions_marker).add(" ");

        // matched characters (orderless) in the match face
        const std::string shown = ellipsize(c.text, std::max(4, ann_col - 4));
        std::size_t pos = 0;
        for (int cp = 0; pos < shown.size(); ++cp) {
            const std::size_t start = pos;
            (void)maya::decode_utf8(shown, pos);
            const bool hit = std::ranges::contains(c.matches, cp);
            t.add(std::string_view(shown).substr(start, pos - start),
                  hit ? Face::completions_match : Face::default_);
        }
        const int keys_w = c.keys.empty() ? 0 : width_of(c.keys) + 2;
        if (!c.annotation.empty() && ann_col < w - 4 - keys_w) {
            t.pad_to(ann_col);
            t.add(ellipsize(c.annotation, w - ann_col - 2 - keys_w), Face::completions_annotation);
        }
        if (keys_w > 0 && keys_w < w - ann_col) {
            t.pad_to(w - 1 - keys_w);
            t.add(c.keys, Face::echo_hint).add(" ");
        }
        t.pad_to(w - 1);
        t.add(bar ? "\u2590" : " ", Face::scroll_bar_thumb);
        lines.push_back(chip(std::move(t), tgt));
    }
    if (lines.empty()) {
        Runs t;
        t.add("  No match", Face::echo_hint);
        lines.push_back(std::move(t).element());
    }
    return v(std::move(lines)).build();
}

} // namespace eemacs::tui
