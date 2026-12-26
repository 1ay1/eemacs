#include <eemacs/tui/widgets/frame/popup/chooser/chooser.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

/// `text` wrapped at word boundaries to `width` columns.
[[nodiscard]] std::vector<std::string> wrap(const std::string& text, int width) {
    std::vector<std::string> out;
    std::string rest = text;
    while (!rest.empty()) {
        std::size_t cut = rest.size();
        if (width_of(rest) > width) {
            cut = 0;
            std::size_t last_space = std::string::npos;
            for (std::size_t i = 0; i < rest.size(); ++i) {
                if (width_of(std::string_view(rest).substr(0, i + 1)) > width) break;
                if (rest[i] == ' ') last_space = i;
                cut = i + 1;
            }
            if (last_space != std::string::npos && last_space > 0) cut = last_space;
        }
        out.push_back(rest.substr(0, cut));
        rest = cut < rest.size() ? rest.substr(cut + (rest[cut] == ' ' ? 1 : 0)) : std::string();
    }
    return out;
}

constexpr int kPad = 2;   // inside the dialog's border, left and right
constexpr int kGap = 2;   // between cards

} // namespace

Extent Chooser::extent() const noexcept {
    const int n = std::max(1, static_cast<int>(options.size()));
    const int inner = n * card_w + (n - 1) * kGap;
    int card_h = 0;
    for (const auto& o : options) {
        const int text = card_w - 4;
        int h = 1 + 1 + static_cast<int>(wrap(o.summary, text).size()) + 1;
        for (const auto& p : o.points) h += static_cast<int>(wrap(p, text - 2).size());
        card_h = std::max(card_h, h + 2);   // + its own border
    }
    const int sub = static_cast<int>(wrap(subtitle, inner).size());
    // border + blank + title + subtitle + blank + cards + blank + footer + border
    return {inner + 2 * kPad + 2, 1 + 1 + 1 + sub + 1 + card_h + 1 + 1 + 1};
}

Element Chooser::view() const {
    using namespace maya::dsl;
    const Extent e = extent();
    const int inner = e.w - 2 - 2 * kPad;
    const maya::Style bg = style(Face::popup);
    const int n = static_cast<int>(options.size());

    std::vector<Element> rows;
    const auto text_row = [&](Runs r) {
        Runs out(bg);
        out.pad(kPad, bg).append(r).pad_to(inner + 2 * kPad, bg);
        rows.push_back(chip(std::move(out)));
    };
    const auto blank = [&] { text_row(Runs(bg)); };

    blank();
    text_row(Runs(bg).add(" e ", Face::page_logo).pad(2, bg).add(ellipsize(title, inner - 5), bg + Face::page_title));
    for (const auto& l : wrap(subtitle, inner)) text_row(Runs(bg).add(l, bg + Face::page_tagline));
    blank();

    // ── the cards, side by side: each is a bordered column of lines ──────
    int card_h = 0;
    std::vector<std::vector<Runs>> bodies;
    for (int i = 0; i < n; ++i) {
        const Option& o = options[static_cast<std::size_t>(i)];
        const bool sel = i == selected;
        const bool hot = ix.hot(target::ChooserOption{static_cast<std::uint8_t>(i)});
        const maya::Style cb = style(sel ? Face::page_card_hot : hot ? Face::page_card : Face::popup);
        const int text = card_w - 4;
        std::vector<Runs> lines;
        lines.push_back(Runs(cb).pad(1, cb).add(sel ? glyph::bullet : glyph::ring, cb + Face::page_key).pad(1, cb)
                            .add(ellipsize(o.title, text - 2), cb + Face::page_card_title));
        lines.push_back(Runs(cb));
        for (const auto& l : wrap(o.summary, text)) lines.push_back(Runs(cb).pad(1, cb).add(l, cb + Face::page_card_summary));
        lines.push_back(Runs(cb));
        for (const auto& p : o.points) {
            bool first = true;
            for (const auto& l : wrap(p, text - 2)) {
                Runs r(cb);
                r.pad(1, cb).add(first ? glyph::check : " ", cb + Face::menu_check).pad(1, cb).add(l, cb);
                lines.push_back(std::move(r));
                first = false;
            }
        }
        card_h = std::max(card_h, static_cast<int>(lines.size()));
        bodies.push_back(std::move(lines));
    }
    std::vector<Element> cards;
    for (int i = 0; i < n; ++i) {
        const bool sel = i == selected;
        const maya::Style cb = style(sel ? Face::page_card_hot : Face::popup);
        auto& lines = bodies[static_cast<std::size_t>(i)];
        while (static_cast<int>(lines.size()) < card_h) lines.push_back(Runs(cb));
        std::vector<Element> col;
        for (auto& l : lines) col.push_back(chip(std::move(l.pad_to(card_w - 2, cb))));
        Element card = (maya::detail::vstack()
                            .border(maya::BorderStyle::Round, fg_of(sel ? Face::page_key : Face::popup_border))
                            .bg(bg_of(sel ? Face::page_card_hot : Face::popup))(std::move(col)) |
                        region(target::ChooserOption{static_cast<std::uint8_t>(i)}))
                           .build();
        if (i > 0) cards.push_back(chip(Runs(bg).pad(kGap, bg)));
        cards.push_back(chip(std::move(card)));
    }
    std::vector<Element> card_row;
    card_row.push_back(chip(Runs(bg).pad(kPad, bg)));
    for (auto& c : cards) card_row.push_back(std::move(c));
    card_row.push_back(chip(Runs(bg).pad(kPad, bg)));
    rows.push_back(maya::dsl::h(std::move(card_row)).build());

    blank();
    {
        Runs foot(bg);
        foot.add(ellipsize(hint, inner - width_of(keys_hint) - 2), bg + Face::page_tagline);
        foot.pad_to(inner - width_of(keys_hint), bg).add(keys_hint, bg + Face::page_key);
        text_row(std::move(foot));
    }

    return (maya::detail::vstack()
                .border(maya::BorderStyle::Round, fg_of(Face::popup_border))
                .bg(bg_of(Face::popup))(std::move(rows)))
        .build();
}

} // namespace eemacs::tui
