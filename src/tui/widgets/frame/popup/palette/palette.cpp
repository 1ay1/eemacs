#include <eemacs/tui/widgets/frame/popup/palette/palette.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

int Palette::field_offset() noexcept { return 1 + width_of(glyph::search) + 2; }

Extent Palette::extent() const noexcept {
    // border + field + rule + list + rule + footer + border
    const int list_h = list.height();
    return {std::max(32, width), 1 + 1 + 1 + list_h + 1 + 1 + 1};
}

Element Palette::view() const {
    using namespace maya::dsl;
    const int inner = extent().w - 2;   // inside the border
    const maya::Style bg = style(Face::popup);
    std::vector<Element> rows;

    // ── the field: icon, input with the cursor (or the placeholder), count ──
    {
        Runs f(bg);
        f.pad(1, bg).add(glyph::search, bg + Face::minibuffer_prompt).pad(2, bg);
        const int room = inner - field_offset() - width_of(count) - 3;
        if (input.empty()) {
            f.add(" ", focus_caret(bg));
            f.add(ellipsize(placeholder, std::max(0, room - 1)), bg + Face::minibuffer_default);
        } else {
            const std::size_t at = byte_of_col(input, cursor);
            f.add(std::string_view(input).substr(0, at), bg + Face::minibuffer_input);
            if (at < input.size()) {
                std::size_t next = at;
                (void)maya::decode_utf8(input, next);
                f.add(std::string_view(input).substr(at, next - at), focus_caret(bg + Face::minibuffer_input));
                f.add(std::string_view(input).substr(next), bg + Face::minibuffer_input);
            } else {
                f.add(" ", focus_caret(bg));
            }
        }
        if (!count.empty()) f.pad_to(inner - width_of(count) - 1, bg).add(count, bg + Face::minibuffer_count);
        f.pad_to(inner, bg);
        rows.push_back(chip(std::move(f), target::Minibuffer{}));
    }
    const auto rule = [&] {
        std::string s;
        for (int c = 0; c < inner; ++c) s += "\u2500";
        rows.push_back(Runs(bg + Face::popup_border).add(s).element());
    };
    rule();

    // ── the candidates (vertico, with groups and marginalia) ────────────────
    Completions c = list;
    c.ix = ix;
    rows.push_back((v(c.view()) | maya::dsl::width(inner) | maya::dsl::height(c.height())).build());
    rule();

    // ── footer: hint left, keys right ───────────────────────────────────────
    {
        Runs foot(bg);
        foot.pad(1, bg);
        const int keys_w = width_of(keys_hint);
        foot.add(ellipsize(hint, std::max(0, inner - keys_w - 4)), bg + Face::echo_hint);
        foot.pad_to(std::max(foot.width(), inner - keys_w - 1), bg).add(keys_hint, bg + Face::minibuffer_count);
        foot.pad_to(inner, bg);
        rows.push_back(std::move(foot).element());
    }

    return (maya::detail::vstack()
                .border(maya::BorderStyle::Round, fg_of(Face::popup_border))
                .bg(bg_of(Face::popup))(std::move(rows)) |
            region(target::Palette{}))
        .build();
}

} // namespace eemacs::tui
