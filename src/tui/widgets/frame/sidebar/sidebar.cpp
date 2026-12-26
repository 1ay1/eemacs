#include <eemacs/tui/widgets/frame/sidebar/sidebar.hpp>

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

/// `s` cut to `cols` columns (code points), with … when it doesn't fit.
[[nodiscard]] std::string fit(const std::string& s, int cols) {
    if (cols <= 0) return {};
    if (col_count(s) <= cols) return s;
    return s.substr(0, byte_of_col(s, cols - 1)) + std::string(glyph::ellipsis);
}

} // namespace

Element Sidebar::view() const {
    using namespace maya::dsl;
    const int inner = std::max(8, width - 1);   // the last column is the │ rule
    const maya::Style base = style(Face::sidebar);

    return sized([self = *this, inner, base](int, int rows_h) {
        std::vector<Element> lines;

        // header: project name, a search glyph (click: filter), branch at the right
        const auto ft = target::SidebarFilter{};
        const maya::Style hb = self.ix.hot(ft) && !self.filter ? style(Face::sidebar_hot) : base;
        Runs head(hb);
        head.pad(1, hb).add(self.title, Face::sidebar_title).pad(1, hb).add(glyph::search, hb + Face::sidebar_chevron);
        if (self.branch) {
            const std::string br = std::string(glyph::branch) + " " + *self.branch;
            head.pad_to(inner - maya::string_width(br) - 1, hb).add(br, hb + Face::sidebar_chevron);
        }
        head.pad_to(inner, hb);
        lines.push_back(chip(std::move(head), ft));

        // the filter line: glyph, query with the cursor, count at the right
        if (self.filter) {
            const Filter& f = *self.filter;
            const maya::Style fb = style(Face::sidebar_current);
            Runs fl(fb);
            fl.pad(1, fb).add(glyph::search, fb + Face::minibuffer_prompt).pad(1, fb);
            const int room = inner - fl.width() - width_of(f.count) - 3;
            fl.add(fit(f.query, std::max(1, room)), fb + Face::minibuffer_input);
            if (f.typing) fl.add(" ", fb + Face::cursor);
            fl.pad_to(inner - width_of(f.count) - 1, fb).add(f.count, fb + Face::minibuffer_count);
            fl.pad_to(inner, fb);
            lines.push_back(chip(std::move(fl), ft));
        }

        const int body_rows = std::max(0, rows_h - static_cast<int>(lines.size()));
        const int last = std::min(static_cast<int>(self.rows.size()), self.top + body_rows);
        for (int i = self.top; i < last; ++i) {
            const Row& r = self.rows[static_cast<std::size_t>(i)];
            const auto t = target::SidebarRow{static_cast<std::uint16_t>(i)};
            const bool hot = self.ix.hot(t) || r.marked || self.cursor == i;
            const maya::Style bg = r.current ? style(Face::sidebar_current) : hot ? style(Face::sidebar_hot) : base;

            // the right edge: git state or the unsaved dot (fixed 2 columns)
            std::string_view mark;
            Face mark_face = Face::sidebar_file;
            if (r.modified) { mark = glyph::modified; mark_face = Face::sidebar_git_modified; }
            else if (r.git == 'M') { mark = "M"; mark_face = Face::sidebar_git_modified; }
            else if (r.git == 'A') { mark = "A"; mark_face = Face::sidebar_git_added; }

            Runs row(bg);
            row.pad(1 + 2 * r.depth, bg);
            if (r.dir) {
                row.add(r.open ? glyph::tri_down : glyph::tri_right, bg + Face::sidebar_chevron).pad(1, bg);
                row.add(glyph::folder, bg + Face::icon_peach).pad(1, bg);
            } else {
                const Icon ic = icon_for(r.name);
                row.pad(2, bg).add(ic.glyph, bg + ic.face).pad(1, bg);
            }
            const int room = inner - row.width() - 3;
            const Face name_face = r.current ? Face::sidebar_current
                                 : r.git == 'A' ? Face::sidebar_git_added
                                 : r.git == 'M' ? Face::sidebar_git_modified
                                 : r.dir ? Face::sidebar_dir : Face::sidebar_file;
            const maya::Style ns = r.current ? bg : bg + name_face;
            const std::string shown = fit(r.name, room);
            if (r.matches.empty()) {
                row.add(shown, ns);
            } else {   // the filter's matched letters, lit (names are ASCII: bytes = columns)
                for (std::size_t b = 0; b < shown.size(); ++b) {
                    const bool hit = std::ranges::find(r.matches, static_cast<int>(b)) != r.matches.end();
                    if ((static_cast<unsigned char>(shown[b]) & 0x80) != 0) { row.add(std::string_view(shown).substr(b), ns); break; }
                    row.add(std::string_view(shown).substr(b, 1), hit ? ns + Face::completions_match : ns);
                }
            }
            row.pad_to(inner - 2, bg);
            if (!mark.empty()) row.add(mark, bg + mark_face);
            row.pad_to(inner, bg);
            lines.push_back(chip(std::move(row), t));
        }
        // the rest of the column carries the panel's background
        for (int i = last - self.top; i < body_rows; ++i) {
            Runs fill(base);
            fill.pad(inner, base);
            lines.push_back(chip(std::move(fill)));
        }
        // every line, panel and rule as one row of exactly `inner + 1` cells
        std::vector<Element> out;
        out.reserve(lines.size());
        for (auto& ln : lines)
            out.push_back(h(std::move(ln), chip(Runs().add(glyph::vbar, Face::sidebar_border))).build());
        return v(std::move(out)).build();
    });
}

} // namespace eemacs::tui
