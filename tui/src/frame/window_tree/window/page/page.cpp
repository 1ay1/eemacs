#include <eemacs/tui/frame/window_tree/window/page/page.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/icons.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/core/text.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

/// `s` cut to `cols` columns, with … when it doesn't fit.
[[nodiscard]] std::string fit(const std::string& s, int cols) {
    if (cols <= 0) return {};
    if (col_count(s) <= cols) return s;
    return s.substr(0, byte_of_col(s, cols - 1)) + std::string(glyph::ellipsis);
}

} // namespace

Element Page::view() const {
    using namespace maya::dsl;
    return sized([self = *this](int w, int h) {
        // a centred column, 40..68 cells wide
        const int col = std::clamp(w - 6, 24, 68);
        const int left = std::max(1, (w - col) / 2);
        std::vector<Element> lines;
        const auto blank = [&] { lines.push_back(chip(Runs().pad(w))); };
        const auto line = [&](Runs r, std::optional<Target> t = std::nullopt) {
            Runs out;
            out.pad(left).append(r);
            out.pad_to(w);
            lines.push_back(chip(std::move(out), t));
        };

        // ── hero: a small logo block, the title, one line of purpose ─────
        blank();
        line(Runs().add(" e ", Face::page_logo).pad(2).add(fit(self.title, col - 5), Face::page_title));
        if (!self.tagline.empty()) {
            // wrap the tagline at word boundaries to the column
            std::string rest = self.tagline;
            while (!rest.empty()) {
                std::size_t cut = rest.size();
                if (col_count(rest) > col - 5) {
                    cut = byte_of_col(rest, col - 5);
                    const auto sp = rest.rfind(' ', cut);
                    if (sp != std::string::npos && sp > 0) cut = sp;
                }
                line(Runs().pad(5).add(rest.substr(0, cut), Face::page_tagline));
                rest = cut < rest.size() ? rest.substr(cut + (rest[cut] == ' ' ? 1 : 0)) : std::string();
            }
        }
        blank();

        // ── START: command rows ──────────────────────────────────────────
        if (!self.actions.empty()) {
            line(Runs().add("START", Face::page_heading));
            // summaries for every row or none (a column that fits the widest shortcut)
            int keys_max = 0;
            for (const auto& a : self.actions) keys_max = std::max(keys_max, col_count(a.keys));
            const int title_w = 18;
            const int summary_room = col - (5 + title_w + 1) - keys_max - 3;
            for (std::size_t i = 0; i + (self.footer_link.empty() ? 0 : 1) < self.actions.size(); ++i) {
                const Action& a = self.actions[i];
                const auto t = target::PageAction{self.window, static_cast<std::uint8_t>(i)};
                const maya::Style bg = style(self.ix.hot(t) ? Face::page_card_hot : Face::page_card);
                Runs r(bg);
                r.pad(1, bg).add(a.icon, bg + Face::page_card_icon).pad(2, bg);
                r.add(fit(a.title, title_w), bg + Face::page_card_title).pad_to(5 + title_w + 1, bg);
                const int keys_w = col_count(a.keys);
                if (summary_room >= 16) r.add(fit(a.summary, summary_room), bg + Face::page_card_summary);
                if (!a.keys.empty()) r.pad_to(col - keys_w - 1, bg).add(a.keys, bg + Face::page_key);
                r.pad_to(col, bg);
                line(std::move(r), t);
            }
            blank();
        }

        // ── RECENT files ─────────────────────────────────────────────────
        if (!self.recent.empty()) {
            line(Runs().add("RECENT", Face::page_heading));
            for (std::size_t i = 0; i < self.recent.size(); ++i) {
                const Recent& rc = self.recent[i];
                const auto t = target::PageRecent{self.window, static_cast<std::uint8_t>(i)};
                const bool hot = self.ix.hot(t);
                const maya::Style bg = hot ? style(Face::page_card_hot) : maya::Style{};
                const Icon ic = icon_for(rc.name);
                Runs r(bg);
                r.pad(1, bg).add(ic.glyph, bg + ic.face).pad(2, bg).add(rc.name, bg + Face::page_card_title).pad(2, bg);
                r.add(fit(rc.where, col - r.width() - 1), bg + Face::page_card_summary).pad_to(col, bg);
                line(std::move(r), t);
            }
            blank();
        }

        // ── footer link ──────────────────────────────────────────────────
        if (!self.footer.empty()) {
            std::string rule;
            for (int i = 0; i < col; ++i) rule += glyph::hbar;
            line(Runs().add(rule, Face::page_rule));
            if (!self.footer_link.empty()) {
                const auto t = target::PageAction{self.window, static_cast<std::uint8_t>(self.actions.size() - 1)};
                Runs r;
                r.add(self.footer, Face::page_tagline).pad(2);
                r.add(self.footer_link + " " + std::string(glyph::arrow_right), self.ix.hot(t) ? Face::page_link : Face::page_key);
                line(std::move(r), t);
            } else {
                line(Runs().add(self.footer, Face::page_tagline));
            }
        }

        // fill the rest; clip if the window is short
        while (static_cast<int>(lines.size()) < h) blank();
        if (static_cast<int>(lines.size()) > h) lines.resize(static_cast<std::size_t>(std::max(0, h)));
        return v(std::move(lines)).build();
    });
}

} // namespace eemacs::tui
