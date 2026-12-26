#include <eemacs/tui/widgets/frame/window_tree/window/page/page.hpp>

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

        // text wrapped at word boundaries to `width` columns, each line indented by `indent`
        const auto wrapped = [&](const std::string& text, int indent, int width, Face f) {
            std::string rest = text;
            while (!rest.empty()) {
                std::size_t cut = rest.size();
                if (col_count(rest) > width) {
                    cut = byte_of_col(rest, width);
                    const auto sp = rest.rfind(' ', cut);
                    if (sp != std::string::npos && sp > 0) cut = sp;
                }
                line(Runs().pad(indent).add(rest.substr(0, cut), f));
                rest = cut < rest.size() ? rest.substr(cut + (rest[cut] == ' ' ? 1 : 0)) : std::string();
            }
        };

        // ── hero: a small logo block, the title, one line of purpose ─────
        blank();
        line(Runs().add(self.badge.empty() ? std::string(" e ") : " " + self.badge + " ", Face::page_logo).pad(2)
                 .add(fit(self.title, col - 5), Face::page_title));
        if (!self.tagline.empty()) wrapped(self.tagline, 5, col - 5, Face::page_tagline);
        blank();

        // ── START: command rows (the footer link's slot alone is not a list) ──
        if (self.actions.size() > (self.footer_link.empty() ? 0u : 1u)) {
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

        // ── settings: title + summary, then the control on its own line ────
        // (a row may hold several targets — one per choice — so it is built
        // from chips: indent, then each control, then the rest of the width)
        const auto row_of = [&](std::vector<Element> parts, int used) {
            std::vector<Element> kids;
            kids.push_back(chip(Runs().pad(left + 1)));
            for (auto& p : parts) kids.push_back(std::move(p));
            kids.push_back(chip(Runs().pad(std::max(0, w - left - 1 - used))));
            lines.push_back(maya::dsl::h(std::move(kids)).build());
        };

        // ── settings tabs: one chip per tab, the open one lit; its summary below ──
        if (!self.tabs.empty()) {
            std::vector<Element> segs;
            int used = 0;
            for (std::size_t i = 0; i < self.tabs.size(); ++i) {
                const bool cur = static_cast<int>(i) == self.tab;
                const auto t = target::PageTab{self.window, static_cast<std::uint8_t>(i)};
                const Face f = cur ? Face::page_choice_on : self.ix.hot(t) ? Face::page_card_hot : Face::page_choice;
                Runs seg(style(f));
                seg.add(" " + self.tabs[i] + " ", f);
                used += seg.width() + 1;
                segs.push_back(chip(std::move(seg), Target{t}));
                segs.push_back(chip(Runs().pad(1)));
            }
            // the strip sits flush with the headings (row_of indents one more)
            std::vector<Element> kids;
            kids.push_back(chip(Runs().pad(left)));
            for (auto& p : segs) kids.push_back(std::move(p));
            kids.push_back(chip(Runs().pad(std::max(0, w - left - used))));
            lines.push_back(maya::dsl::h(std::move(kids)).build());
            if (!self.tab_summary.empty()) wrapped(self.tab_summary, 0, col, Face::page_card_summary);
            blank();
        }

        int flat = 0;
        for (const Group& g : self.settings) {
            line(Runs().add(g.heading, Face::page_heading));
            for (const Setting& s : g.items) {
                const bool locked = !s.locked.empty();
                const int index = s.index >= 0 ? s.index : flat;
                // a locked setting's controls are drawn, but take no clicks
                const auto at = [&](int opt) -> std::optional<Target> {
                    if (locked) return std::nullopt;
                    return target::PageSetting{self.window, static_cast<std::uint8_t>(index), static_cast<std::uint16_t>(opt)};
                };
                const auto hot_at = [&](int opt) { const auto t = at(opt); return t && self.ix.hot(*t); };
                if (s.options.empty() && !s.themes) {
                    // a switch: the whole title row toggles; [ on ] / [ off ] at the right
                    const bool on_ = s.value != 0;
                    const bool hot = hot_at(0);
                    const maya::Style bg = hot ? style(Face::page_card_hot) : maya::Style{};
                    Runs r(bg);
                    r.pad(1, bg).add(fit(s.title, col - 10), bg + (s.disabled ? Face::page_card_summary : Face::page_card_title));
                    r.pad_to(col - 6, bg).add(on_ ? "  on " : " off ",
                                              locked ? Face::page_switch_off : on_ ? Face::page_switch_on : Face::page_switch_off);
                    r.pad_to(col, bg);
                    line(std::move(r), at(0));
                } else {
                    line(Runs().pad(1).add(fit(s.title, col - 2), s.disabled ? Face::page_card_summary : Face::page_card_title));
                }
                if (!s.summary.empty()) wrapped(s.summary, 1, col - 2, Face::page_card_summary);
                if (!s.lisp.empty()) line(Runs().pad(1).add(fit(s.lisp, col - 2), Face::page_lisp));
                if (locked)
                    line(Runs().pad(1).add(glyph::lock, Face::warning).pad(1).add(fit(s.locked, col - 4), Face::echo_warning));
                if (s.themes) {
                    // one row per theme: ●/○, its name, and a strip of its own colours
                    for (std::size_t o = 0; o < s.options.size(); ++o) {
                        const bool cur = static_cast<int>(o) == s.value;
                        if (locked && !cur) continue;   // init.el picks the theme: show only its choice
                        const bool hot = hot_at(static_cast<int>(o));
                        const maya::Style bg = hot ? style(Face::page_card_hot) : maya::Style{};
                        Runs r(bg);
                        r.pad(2, bg).add(cur ? glyph::bullet : glyph::ring, cur ? bg + Face::page_key : bg + Face::page_card_summary)
                            .pad(1, bg).add(fit(s.options[o], 22), cur ? bg + Face::page_card_title : bg + Face::page_card_summary);
                        r.pad_to(28, bg);
                        if (o < s.swatches.size())
                            for (const auto& colour : s.swatches[o]) r.add("\u2588\u2588", maya::Style{}.with_fg(colour));
                        r.pad_to(col, bg);
                        line(std::move(r), at(static_cast<int>(o)));
                    }
                } else if (!s.options.empty()) {
                    // a segmented choice: one chip per option, the current one lit
                    std::vector<Element> segs;
                    int used = 0;
                    for (std::size_t o = 0; o < s.options.size(); ++o) {
                        const bool cur = static_cast<int>(o) == s.value;
                        const auto t = at(static_cast<int>(o));
                        const Face f = cur && !locked && !s.disabled ? Face::page_choice_on
                                     : cur            ? Face::page_card_hot
                                     : t && self.ix.hot(*t) ? Face::page_card_hot : Face::page_choice;
                        Runs seg(style(f));
                        seg.add(" " + s.options[o] + " ", f);
                        used += seg.width() + 1;
                        segs.push_back(chip(std::move(seg), t));
                        segs.push_back(chip(Runs().pad(1)));
                    }
                    row_of(std::move(segs), used);
                }
                blank();
                ++flat;
            }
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

        // fill the rest; scroll and clip if the page is taller than the window
        const int max_top = std::max(0, static_cast<int>(lines.size()) - h);
        const int first = std::clamp(self.top, 0, max_top);
        if (first > 0) lines.erase(lines.begin(), lines.begin() + first);
        while (static_cast<int>(lines.size()) < h) blank();
        if (static_cast<int>(lines.size()) > h) lines.resize(static_cast<std::size_t>(std::max(0, h)));
        return v(std::move(lines)).build();
    });
}

} // namespace eemacs::tui
