#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_area.hpp>

#include <algorithm>
#include <cmath>

#include <eemacs/core/display.hpp>
#include <eemacs/core/brackets.hpp>
#include <eemacs/core/colour_literals.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/controls/wash/wash.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/caret/caret.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/extra_caret/extra_caret.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/gutter/lisp_mark/lisp_mark.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/inline_image/inline_image.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/minimap/minimap.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/selection/selection.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sideline/sideline.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sideways_bar/sideways_bar.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/squiggle/squiggle.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/sticky/sticky.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_line/text_line.hpp>

namespace eemacs::gui {

namespace {

using namespace mayag::dsl;
using mayag::pct;
using Token = mayag::var::Token;

[[nodiscard]] Token severity_token(Severity s) noexcept {
    switch (s) {
        case Severity::error:   return face::fg_error;
        case Severity::warning: return face::fg_warning;
        case Severity::note:    return face::fg_info;
    }
    return face::fg_info;
}

[[nodiscard]] Token highlight_token(OverlayKind k) noexcept {
    switch (k) {
        case OverlayKind::search:        return face::lazy_highlight;
        case OverlayKind::current_match: return face::match;
        case OverlayKind::paren:         return face::paren_match;
        case OverlayKind::error:         return face::fade(face::fg_error, 0.25f);
        case OverlayKind::warning:       return face::fade(face::fg_warning, 0.25f);
        case OverlayKind::note:          return face::fade(face::fg_info, 0.25f);
        case OverlayKind::cursor:        return face::cursor;
        case OverlayKind::region:        return face::region;
        case OverlayKind::occurrence:    return face::fade(face::fg_default, 0.11f);
        case OverlayKind::scope: case OverlayKind::face: case OverlayKind::unused: case OverlayKind::deprecated: break;   // drawn their own way
    }
    return face::lazy_highlight;
}

[[nodiscard]] int indent_of(std::string_view s, int tab) noexcept {
    int n = 0;
    for (char ch : s) {
        if (ch == ' ') ++n;
        else if (ch == '\t') n += tab - n % tab;
        else return n;
    }
    return -1;   // blank line
}


} // namespace

Pos TextArea::pos_at(const Text& t, const eemacs::core::LineScroll& s, const Look& l, mayag::Vec2 local,
                     const eemacs::core::DisplayMap* dm, float text_left) noexcept {
    if (t.line_count() == 0) return {};
    int li = std::clamp(s.line_at(local.y, l.line_h), 0, t.line_count() - 1);
    const int x = static_cast<int>(std::round((local.x - text_left) / l.cell_w));
    int col = x;
    if (dm) {
        // rows skip folded lines and span tall and wrapped ones: walk the shown lines from the top
        int row = 0;
        if (local.y + s.frac >= 0) {
            row = static_cast<int>((local.y + s.frac) / l.line_h);
            li = dm->next_shown(std::clamp(s.top, 0, t.line_count() - 1));
            for (int high; li + 1 < t.line_count() && row >= (high = 1 + dm->extra_rows(li)); li = dm->next_shown(li + 1)) row -= high;
            li = std::min(li, t.line_count() - 1);
        }
        col = dm->col_at(li, row, std::max(0, x));
    }
    return {li, std::clamp(col, 0, col_count(t.line(li)))};
}

namespace {
/// The text column's width in px as layout measured it (a guess before the first frame).
[[nodiscard]] float text_width(const Viewport& vp, const Look& l) noexcept {
    const float w = vp.scroll && vp.scroll->viewport.x > 0 ? vp.scroll->viewport.x : 800.0f;
    return std::max(l.cell_w, w - TextArea::kTextX - static_cast<float>(vp.left_margin + vp.right_margin) * l.cell_w);
}
} // namespace

float TextArea::view_height(const Viewport& vp) noexcept {
    return vp.scroll && vp.scroll->viewport.y > 0 ? vp.scroll->viewport.y : 600.0f;
}

void TextArea::scroll(Viewport& vp, float dy, const Look& l) noexcept {
    const auto* dm = shown(vp, l);
    const int n = vp.text->line_count();
    if (!dm || !vp.wrap) { vp.pos.by(dy, l.line_h, n); return; }
    // through rows: the first line may be part way up its own
    const auto high = [&](int li) { return static_cast<float>(1 + dm->extra_rows(li)) * l.line_h; };
    float px = vp.pos.frac + dy;
    int top = std::clamp(vp.pos.top, 0, std::max(0, n - 1));
    while (px < 0 && top > 0) {
        do --top; while (top > 0 && dm->hidden(top));
        px += high(top);
    }
    while (top + 1 < n && px >= high(top)) {
        px -= high(top);
        top = dm->next_shown(top + 1);
    }
    vp.pos.to(std::min(top, n - 1), n, std::max(0.0f, px));
}

const eemacs::core::DisplayMap* TextArea::shown(const Viewport& vp, const Look& l) {
    if (!vp.wrap || !vp.display) return vp.display.get();
    auto& w = *vp.wrapped;
    const int cols = wrap_columns(vp, l);
    if (w.from != vp.display || w.cols != cols) {   // (what Lisp was told stays: told again at each frame, the two never rest)
        w.from = vp.display;
        w.map = vp.display->with_wrap(cols);
        w.cols = cols;
    }
    return w.map.get();
}

mayag::Vec2 TextArea::place(const Viewport& vp, const Look& l, Pos p) {
    const auto* dm = shown(vp, l);
    int rows = p.line - vp.pos.top;
    if (dm && rows > 0) rows += dm->extra_in(vp.pos.top, p.line) - dm->hidden_in(vp.pos.top, p.line);
    const auto cell = dm ? dm->cell_of(p.line, p.col) : eemacs::core::DisplayMap::Cell{0, p.col};
    return {text_x(vp, l) + static_cast<float>(cell.x) * l.cell_w, static_cast<float>(rows + cell.row) * l.line_h - vp.pos.frac};
}

void TextArea::center_on(Viewport& vp, int line, const Look& l) noexcept {
    const int above = static_cast<int>(view_height(vp) / 3 / std::max(1.0f, l.line_h));
    vp.pos.to(std::max(0, line - above), vp.text->line_count());
}

void TextArea::reveal(Viewport& vp, const Look& l, bool centre) noexcept {
    const int rows = std::max(1, static_cast<int>(view_height(vp) / std::max(1.0f, l.line_h)));
    const auto* dm = shown(vp, l);
    if (!dm || !vp.wrap || vp.point.line < vp.pos.top || vp.point.line - vp.pos.top > 2 * rows) {
        vp.pos.reveal(vp.point.line, rows, vp.text->line_count(), centre);
        if (!dm || !vp.wrap) return;
    }
    // wrapped lines take more rows than one: on until point's row is in, with the margin
    const float room = view_height(vp) - static_cast<float>(1 + std::min(3, rows / 4)) * l.line_h;
    if (const float y = place(vp, l, vp.point).y; y > room) scroll(vp, std::ceil((y - room) / l.line_h) * l.line_h, l);
    else if (y < 0) scroll(vp, y, l);
}

int TextArea::wrap_columns(const Viewport& vp, const Look& l) noexcept {
    return std::max(20, static_cast<int>(text_width(vp, l) / l.cell_w) - 1);
}

float TextArea::max_left(const Viewport& vp, const Look& l) {
    const auto* dm = shown(vp, l);
    const Text& t = *vp.text;
    const int first = std::clamp(vp.pos.top, 0, std::max(0, t.line_count() - 1));
    const int last = std::min(t.line_count(), first + vp.pos.visible(view_height(vp), l.line_h) + 1);
    int cols = 0;
    for (int li = first; li < last; ++li) {
        const std::string_view s = t.line(li);
        if (vp.wrap && s.size() <= 20000) continue;
        // a very long line: its bytes will do, counting its characters every frame won't
        const int n = s.size() > 4096 ? static_cast<int>(s.size()) : col_count(s);
        cols = std::max(cols, dm && s.size() <= 4096 ? dm->display_col(li, n) : n);
    }
    const float over = static_cast<float>(cols) * l.cell_w - text_width(vp, l);
    return over > 0 ? over + 4 * l.cell_w : 0;   // room after the longest line's end
}

void TextArea::scroll_sideways(Viewport& vp, float dx, const Look& l) {
    // what is on screen now may be shorter than where it already is: never jump back
    vp.left = std::clamp(vp.left + dx, 0.0f, std::max(max_left(vp, l), dx < 0 ? vp.left : 0.0f));
}

void TextArea::reveal_column(Viewport& vp, const Look& l) {
    if (vp.wrap && vp.text->line(vp.point.line).size() <= 20000) { vp.left = 0; return; }
    const int col = vp.display && vp.display->rtl(vp.point.line) ? vp.display->cell_of(vp.point.line, vp.point.col).x
                    : vp.display ? vp.display->display_col(vp.point.line, vp.point.col) : vp.point.col;
    const float x = static_cast<float>(col) * l.cell_w, w = text_width(vp, l), room = std::min(4 * l.cell_w, w / 4);
    if (x + l.cell_w <= w) vp.left = std::min(vp.left, x < vp.left + room ? 0.0f : vp.left);   // the line's start again
    if (x - room < vp.left) vp.left = std::max(0.0f, x - room);
    else if (x + room > vp.left + w) vp.left = x + room - w;
}

std::pair<float, float> TextArea::side_thumb(float view_w, float left, float most) noexcept {
    const float w = std::max(32.0f, view_w * view_w / (view_w + most));
    return {(view_w - w) * std::clamp(left / most, 0.0f, 1.0f), w};
}

void TextArea::drag_side_bar(Viewport& vp, float x, const Look& l) {
    const float most = std::max(max_left(vp, l), vp.left), vw = vp.scroll->viewport.x;
    if (most <= 0 || vw <= 0) return;
    const float w = side_thumb(vw, 0, most).second;
    vp.left = std::clamp((x - w / 2) / std::max(1.0f, vw - w), 0.0f, 1.0f) * most;
}

Node TextArea::view(const Ctx& c) const {
    const Text& t = *vp.text;
    const Look& l = look;
    const mayag::ScrollState& st = *vp.scroll;
    const float lh = l.line_h, cw = l.cell_w;
    // Lisp's margins (left-margin-width, olivetti): the text starts after the left one
    const float tx = text_x(vp, l);

    // Viewport size as layout measured it last frame (first frame: the window).
    const float vp_h = st.viewport.y > 0 ? st.viewport.y : c.size.y;
    const float vp_w = st.viewport.x > 0 ? st.viewport.x : c.size.x;
    const int n = t.line_count();
    // Where the view is: Emacs's window-start + vscroll. Every on-screen y is
    // (line - first) * lh - frac, a small exact number in a file of any
    // length. `frac` is snapped to device pixels, so a row's y is on the
    // device grid and its recorded instances replay while a trackpad scrolls.
    const float dpi = c.dpi_scale > 0 ? c.dpi_scale : 1.0f;
    const int first = std::clamp(vp.pos.top, 0, std::max(0, n - 1));
    const float frac = std::round(vp.pos.frac * dpi) / dpi;
    int last = std::min(n, first + vp.pos.visible(vp_h, lh) + 1);
    const auto* dm = shown(vp, l);
    if (dm) last = std::min(n, last + dm->hidden_in(first, n));
    // Lisp's display map: folded lines take no row, and display/overlay
    // strings move the columns after them
    const auto shown = [&](int line) { return !dm || !dm->hidden(line); };
    // folded lines take no row; one with a tall image, or a wrapped one, several
    std::vector<int> row_of(static_cast<std::size_t>(std::max(0, last - first)) + 1, 0);
    for (int li = first, row = 0; li <= last; ++li) {
        row_of[static_cast<std::size_t>(li - first)] = row;
        if (dm && li < last) row += dm->hidden(li) ? 0 : 1 + dm->extra_rows(li);
        else ++row;
    }
    const auto row_y = [&](int line) {
        return static_cast<float>(row_of[static_cast<std::size_t>(std::clamp(line, first, last) - first)]) * lh - frac;
    };
    // a very long line is looked through once a frame, not for each thing on it
    std::vector<std::pair<int, bool>> looked;
    const auto dm_of = [&](int line) -> const eemacs::core::DisplayMap* {
        if (!dm || line < 0 || line >= n || t.line(line).size() < 4096) return dm;
        for (const auto& [seen, plain] : looked)
            if (seen == line) return plain ? nullptr : dm;
        looked.emplace_back(line, dm->plain(line));
        return looked.back().second ? nullptr : dm;
    };
    const auto lcol_x = [&](int line, int col) {
        const auto* d = dm_of(line);
        if (d && d->rtl(line)) return tx + static_cast<float>(d->cell_of(line, col).x) * cw;   // (as drawn: DisplayMap::rtl)
        return tx + static_cast<float>(d ? d->display_col(line, col) : col) * cw;
    };
    // a wrapped line's rows: what is on it is placed cell by cell
    const auto wraps = [&](int line) { return vp.wrap && dm && !dm->rows(line).next.empty(); };
    const auto place_on = [&](int line, int col) {
        if (!wraps(line)) return mayag::Vec2{lcol_x(line, col), row_y(line)};
        const auto at = dm->cell_of(line, col);
        return mayag::Vec2{tx + static_cast<float>(at.x) * cw, row_y(line) + static_cast<float>(at.row) * lh};
    };
    /// The boxes columns [a, b) of a line cover, one a row: f(x, y, width).
    const auto boxes = [&](int line, int a, int b, auto f) {
        if (const auto* d = dm_of(line); d && d->rtl(line)) {
            // read right to left, a stretch of columns is not one stretch of cells:
            // a box for each run of cells side by side
            const int cols = col_count(t.line(line));
            int row = -1, x0 = 0, x1 = 0;
            const auto out = [&] {
                if (row >= 0 && x1 > x0) f(tx + static_cast<float>(x0) * cw, row_y(line) + static_cast<float>(row) * lh, static_cast<float>(x1 - x0) * cw);
            };
            const auto add = [&](int r, int x, int w) {
                if (w <= 0) return;
                if (r == row && x <= x1 && x + w >= x0) { x0 = std::min(x0, x); x1 = std::max(x1, x + w); return; }
                out();
                row = r, x0 = x, x1 = x + w;
            };
            for (int c = std::max(0, a); c < std::min(b, cols); ++c) {
                const auto sp = d->span_of(line, c);
                add(sp.row, sp.x, sp.w);
            }
            if (b > cols) {   // past the text: the cell after it
                const auto end = d->cell_of(line, cols);
                add(end.row, end.x, b - cols);
            }
            out();
            return;
        }
        if (!wraps(line)) { f(lcol_x(line, a), row_y(line), lcol_x(line, b) - lcol_x(line, a)); return; }
        const auto& rows = dm->rows(line).next;
        for (std::size_t k = 0; k <= rows.size(); ++k) {
            const int from = std::max(a, k == 0 ? 0 : rows[k - 1].col), to = k < rows.size() ? std::min(b, rows[k].col) : b;
            if (to <= from) continue;
            const auto at = place_on(line, from);
            f(at.x, at.y, static_cast<float>(dm->display_col(line, to) - dm->display_col(line, from)) * cw);
        }
    };
    const auto high = [&](int line) { return static_cast<float>(wraps(line) ? 1 + dm->rows(line).next.size() : 1) * lh; };
    const auto col_x = [&](int col) { return tx + static_cast<float>(col) * cw; };
    // A hairline sits on the device grid: at a column's own x (8.4 px a cell)
    // it straddled two pixels, a little of each, differently at every level.
    const auto snap = [&](float v) { return std::round(v * dpi) / dpi; };
    const Pos point = vp.point;
    std::vector<Node> layers;
    const Token ground = !display.cursor && !selected ? face::bg_popup : selected ? face::bg_window : face::bg_window_dim;

    // sticky scroll: the lines that open the blocks the top of the view is
    // in. Never over the line the cursor is on (the rows let go of it), nor
    // where rows aren't lines (wrapped text, a fold at the top).
    std::vector<int> pinned;
    if (display.sticky && l.sticky_rows > 0 && !vp.wrap && first > 0 && vp_h > 8 * lh &&
        !(dm && dm->hidden_in(first, std::min(n, first + l.sticky_rows + 1)) > 0)) {
        pinned = StickyLines::of(t, first, dm ? dm->tab_width() : 4, l.sticky_rows);
        if (selected && point.line >= first && point.line < first + static_cast<int>(pinned.size()))
            pinned.resize(static_cast<std::size_t>(point.line - first));
    }

    // hl-line
    if (display.hl_line && selected && point.line >= first && point.line < last)
        layers.push_back(Wash{.at = {0, row_y(point.line)}, .size = {vp_w, high(point.line)}, .ink = face::hl_line}.view(c));
    if (vp.debug)   // the line the program is stopped at
        for (const auto& [line, kind] : *vp.debug)
            if ((kind & 2) && line >= first && line < last && shown(line))
                layers.push_back(Wash{.at = {0, row_y(line)}, .size = {vp_w, high(line)}, .ink = face::fade(face::fg_warning, 0.09f)}.view(c));

    // fill-column rule
    if (display.fill_column)
        layers.push_back(Wash{.at = {snap(col_x(*display.fill_column)), 0}, .size = {1, vp_h}, .ink = face::fill_column}.view(c));

    // indent guides (the guide of the block containing point is brighter)
    if (display.indent_guides) {
        // one at each level a line is nested in; a blank line is as deep as the
        // shallower of its neighbours, so a block's guides end with it
        const int tab = dm ? dm->tab_width() : 4;
        // (a line at the margin that says nothing of nesting -- `#endif`, a `# comment` --
        // is as a blank one: the guides run on through it)
        const auto indent = [&](int li) {
            const std::string_view s = t.line(li);
            return !s.empty() && s.front() == '#' ? -1 : indent_of(s, tab);
        };
        int halves = 0, indented = 0, tabbed = 0;
        for (int li = first; li < last; ++li)
            if (const int ind = indent(li); ind > 0) ++indented, halves += ind % 4 == 2, tabbed += t.line(li)[0] == '\t';
        // the file indents by tabs, by 2 or by 4
        const int unit = tabbed * 2 > indented ? tab : halves * 4 > indented ? 2 : 4;
        const auto near = [&](int li, int step) {
            for (int k = 0; k < 200 && li >= 0 && li < n; ++k, li += step)
                if (const int ind = indent(li); ind >= 0) return ind;
            return 0;
        };
        const int cur_indent = std::max(0, indent(point.line));
        const int cur_guide = cur_indent > 0 ? (cur_indent - 1) / unit * unit : -1;
        // the block the cursor is in: the lines around it nested deeper than its guide
        int blk_a = point.line, blk_b = point.line;
        if (cur_guide >= 0 && selected) {
            const auto inside = [&](int li) { const int i = indent(li); return i < 0 || i > cur_guide; };
            for (int k = 0; k < 4000 && blk_a > 0 && inside(blk_a - 1); ++k) --blk_a;
            for (int k = 0; k < 4000 && blk_b + 1 < n && inside(blk_b + 1); ++k) ++blk_b;
        }
        // a guide is ONE stroke down the rows it spans: row by row, each piece's
        // soft ends left a seam between lines while scrolling
        struct Run { float y0 = 0, y1 = 0; bool open = false, hot = false; };
        constexpr int kGuides = 17;
        Run open[kGuides]{};
        const auto close = [&](int k) {
            Run& r = open[k];
            if (!r.open) return;
            layers.push_back(Wash{.at = {snap(col_x(k * unit) + 1), r.y0}, .size = {1, r.y1 - r.y0},
                                  .ink = face::fade(face::fg_default, r.hot ? 0.20f : 0.065f)}.view(c));
            r.open = false;
        };
        // A line far deeper than the code above it is not that many blocks in:
        // arguments aligned under a call's bracket (30 columns on) drew a
        // fence of guides through the gap. Two levels at most are believed.
        int level = -1;   // the indentation of the last line that was a level of its own
        const auto cap = [&] { return level < 0 ? 1 << 20 : level + 2 * unit; };
        const auto nested = [&](int ind) {
            if (ind > cap()) return cap();
            level = ind;
            return ind;
        };
        for (int li = std::max(0, first - 80); li < first; ++li)
            if (const int ind = indent(li); ind >= 0) (void)nested(ind);
        int above = std::min(near(first, -1), cap()), below = -1;
        for (int li = first; li < last; ++li) {
            int ind = indent(li);
            if (ind >= 0) above = ind = nested(ind), below = -1;
            else {
                if (below < 0) below = std::min(near(li, 1), cap());
                ind = std::min(above, below);
            }
            if (!shown(li)) continue;
            const float y = row_y(li), hh = high(li);
            for (int k = 0; k < kGuides; ++k) {
                const bool has = k * unit < ind;
                const bool hot = selected && k * unit == cur_guide && li >= blk_a && li <= blk_b;
                Run& r = open[k];
                if (r.open && (!has || r.hot != hot || std::abs(r.y1 - y) > 0.5f)) close(k);
                if (!has) continue;
                if (r.open) r.y1 = y + hh;
                else r = {y, y + hh, true, hot};
            }
        }
        for (int k = 0; k < kGuides; ++k) close(k);
    }

    // search / paren highlights: each visible line asks the index for its own
    struct Tagged { int line, beg, end; OverlayKind kind; };
    std::vector<Tagged> tagged;   // unused / deprecated: drawn over the text, below
    // (every cursor of several blinks as the one typed at does)
    float glow = 1.0f;
    if (selected && l.blink) {
        auto& k = *vp.caret_clock;
        if (k.line != point.line || k.col != point.col || c.time < k.since) k = {point.line, point.col, c.time};
        glow = l.caret_glow(c, k.since);
    }
    {
        std::vector<eemacs::core::OverlayOnLine> on;
        for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
            vp.decorations.on(li, on);
            if (on.empty()) continue;
            // what lies over what: other uses of a name, every match, brackets,
            // problems, and on top the match the search is at (Emacs's overlay
            // priorities; in column order the last one drawn hid the rest)
            const auto rank = [](OverlayKind k) {
                return k == OverlayKind::scope ? -2 : k == OverlayKind::face ? -1 : k == OverlayKind::occurrence ? 0 : k == OverlayKind::search ? 1 : k == OverlayKind::paren ? 2
                     : k == OverlayKind::current_match ? 4 : 3;
            };
            std::ranges::stable_sort(on, [&](const auto& a, const auto& b) {
                if (rank(a.kind) != rank(b.kind)) return rank(a.kind) < rank(b.kind);
                // the words that differ lie on the lines that do
                return a.kind == OverlayKind::face && static_cast<long long>(a.end) - a.beg > static_cast<long long>(b.end) - b.beg;
            });
            const int cols = col_count(t.line(li));
            for (std::size_t oi = 0; oi < on.size(); ++oi) {
                const auto& o = on[oi];
                if (o.kind == OverlayKind::cursor) {   // another cursor: the caret's shape, and its blink
                    if (l.caret != Look::Caret::none)
                        layers.push_back(ExtraCaret{.look = l, .at = place_on(li, o.beg), .glow = glow}.view(c));
                    continue;
                }
                if (o.kind == OverlayKind::scope) {   // the lines a replace is kept to: the whole row, faintly
                    layers.push_back(Wash{.at = {0, row_y(li)}, .size = {vp_w, high(li)}, .ink = face::fade(face::region, 0.38f)}.view(c));
                    continue;
                }
                if (o.kind == OverlayKind::face) {
                    if (!t.faces || o.face >= t.faces->styles.size()) continue;
                    const auto x = t.faces->styles[o.face].bg;
                    const auto ink = mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
                    if (o.beg == 0 && o.end > cols) {   // whole lines: the whole row
                        layers.push_back(Wash{.at = {0, row_y(li)}, .size = {vp_w, high(li)}, .ink = ink}.view(c));
                        continue;
                    }
                    if (o.beg >= cols && o.end > cols) {   // what the line's end is on goes on to the window's edge
                        const auto p = place_on(li, cols);
                        layers.push_back(Wash{.at = {p.x, p.y}, .size = {std::max(0.0f, vp_w - p.x), lh}, .ink = ink}.view(c));
                        continue;
                    }
                    if (const int b = std::min(o.end, cols); b > o.beg)
                        boxes(li, o.beg, b, [&](float x0, float y, float w) {
                            layers.push_back(Wash{.at = {x0, y}, .size = {w, lh}, .ink = ink, .radius = 3}.view(c));
                        });
                    continue;
                }
                if (o.kind == OverlayKind::region) {   // its selection, drawn as the region is
                    const int b = std::min(o.end, cols + 1);
                    if (b <= o.beg) continue;
                    boxes(li, o.beg, b, [&](float x, float y, float w) {
                        layers.push_back(Wash{.at = {x, y}, .size = {w, lh}, .ink = selected ? face::region : face::region_dim,
                                              .radius = 4}.view(c));
                    });
                    continue;
                }
                const int b = std::min(o.end, cols);
                if (b <= o.beg) continue;
                if (o.kind == OverlayKind::unused || o.kind == OverlayKind::deprecated) {
                    tagged.push_back({li, o.beg, b, o.kind});
                    continue;
                }
                if (o.kind == OverlayKind::occurrence) {   // said once: a match there, or the same use twice, is one wash
                    bool said = false;
                    for (std::size_t k = 0; k < on.size() && !said; ++k)
                        said = k != oi && on[k].beg == o.beg && on[k].end == o.end &&
                               (on[k].kind == OverlayKind::search || on[k].kind == OverlayKind::current_match ||
                                (on[k].kind == OverlayKind::occurrence && k < oi));
                    if (said) continue;
                }
                const bool at = o.kind == OverlayKind::current_match;
                boxes(li, o.beg, b, [&](float x, float y, float w) {
                    layers.push_back(Wash{.at = {x - 1, y + 1}, .size = {w + 2, lh - 2}, .ink = highlight_token(o.kind), .radius = 3,
                                          .edge = at ? std::optional<Wash::Ink>(face::fade(face::fg_default, 0.55f)) : std::nullopt}.view(c));
                });
            }
        }
    }

    // region: one shape, a span a row, extending one cell past EOL when the
    // newline is selected (so a multi-line region reads as a block)
    if (vp.mark) {
        const Range r{*vp.mark, point};
        Selection sel{.look = l, .area = {vp_w, vp_h}, .ink = selected ? face::region : face::region_dim,
                      .ground = selected ? face::bg_window : face::bg_window_dim,
                      .lit_y = display.hl_line && selected && point.line >= first && point.line < last && !wraps(point.line)
                                   ? row_y(point.line) : -1.0f};
        std::vector<Node> marks;   // over the selection's wash
        for (int li = std::max(first, r.ordered().beg.line); li < last && li <= r.ordered().end.line; ++li) {
            if (!shown(li)) continue;
            const ColSpan sp = span_on(r, li);
            if (sp.empty()) continue;
            const int eol = col_count(t.line(li));
            const int b = sp.last == kEol ? eol + 1 : std::min(sp.last, eol + 1);
            boxes(li, sp.first, b, [&](float x, float y, float w) { sel.spans.push_back({x, y, w}); });
            // what is selected shows its spaces (a dot) and tabs (an arrow), as
            // Zed does: one run of text a row, cell for cell under the code
            if (l.selection_ws && !wraps(li)) {
                const std::string_view s = t.line(li);
                const auto* d = dm_of(li);
                const int to = std::min({b, eol, sp.first + 600});
                std::string dots;
                bool any = false;
                std::size_t at = byte_of_col(s, sp.first);
                for (int k = sp.first; k < to && at < s.size(); ++k) {
                    const int cells = d ? d->display_col(li, k + 1) - d->display_col(li, k) : 1;
                    const char ch = s[at];
                    if (ch == ' ' && cells == 1) dots += "\u00b7", any = true;
                    else if (ch == '\t' && cells >= 1) {   // an arrow of its own: its glyph may come from another font
                        marks.push_back((h(text<"\u2192"> | font(l.code * 0.8f) | fg(face::fade(face::fg_default, 0.24f))) |
                                          size(cw, lh) | center | absolute(lcol_x(li, k), row_y(li))).build());
                        dots.append(static_cast<std::size_t>(cells), ' ');
                    } else dots.append(static_cast<std::size_t>(std::max(0, cells)), ' ');
                    ++at;
                    while (at < s.size() && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) ++at;
                }
                if (any && !(d && d->rtl(li)))   // (in a line read right to left its spaces are not where a row of dots would put them)
                    marks.push_back((h(text_owned(std::move(dots)) | font(l.code) | monospace | no_ligatures | clip_text |
                                        fg(face::fade(face::fg_default, 0.22f))) |
                                      height(lh) | align(mayag::Align::center) | absolute(lcol_x(li, sp.first), row_y(li))).build());
            }
        }
        if (!sel.spans.empty()) layers.push_back(sel.view(c));
        for (auto& mk : marks) layers.push_back(std::move(mk));
    }

    // a colour written here, shown: a bar of it under its text, edged when it
    // is nearly the page's own
    if (display.colours != ColourBars::off)
        for (int li = first; li < last; ++li) {
            const std::string_view s = t.line(li);
            if (!shown(li) || s.size() > 4000) continue;
            for (const auto& c0 : eemacs::core::colour_literals(s, display.colours == ColourBars::all)) {
                const auto ink = mayag::rgb8(c0.r, c0.g, c0.b, c0.a);
                const auto light = [](const mayag::Color<mayag::Srgb>& k) { return 0.3f * k.c0 + 0.59f * k.c1 + 0.11f * k.c2; };
                const bool faint = std::abs(light(ink) - light(l.theme->bg_window)) < 0.12f || c0.a < 90;
                boxes(li, c0.beg, c0.end, [&](float x, float y, float w) {
                    if (faint) layers.push_back(Wash{.at = {x - 1, y + lh - 5}, .size = {w + 2, 5}, .ink = face::fade(face::fg_default, 0.4f), .radius = 2.5f}.view(c));
                    if (faint) layers.push_back(Wash{.at = {x, y + lh - 4}, .size = {w, 3}, .ink = face::bg_window, .radius = 1.5f}.view(c));
                    layers.push_back(Wash{.at = {x, y + lh - 4}, .size = {w, 3}, .ink = ink, .radius = 1.5f}.view(c));
                });
            }
        }

    // trailing whitespace (not on the line being edited)
    if (display.trailing_whitespace)
        for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
            if (li == point.line && selected) continue;
            const std::string_view s = t.line(li);
            std::size_t e = s.size();
            while (e > 0 && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
            if (e == s.size() || e == 0) continue;
            int a = col_count(s.substr(0, e));
            const int b = col_count(s);
            // whitespace shown as something else (an image, a display string)
            // isn't trailing whitespace on screen, nor is what precedes it
            if (dm_of(li))
                for (const auto& ed : dm->edits(li))
                    if (ed.end > a || (ed.beg == ed.end && ed.beg >= a && ed.width > 0)) a = std::max(a, ed.end);
            if (a >= b) continue;
            layers.push_back(Wash{.at = {place_on(li, a).x, place_on(li, a).y + 2}, .size = {static_cast<float>(b - a) * cw, lh - 4},
                                  .ink = face::trailing_ws, .radius = 2}.view(c));
        }

    // Lisp's mouse-face under the pointer: a wash behind its text (its own
    // background when the mouse-face names one)
    if (vp.hovered >= 0 && vp.hovered < static_cast<int>(vp.hover.size())) {
        const auto& hr = vp.hover[static_cast<std::size_t>(vp.hovered)];
        const auto* styles = t.faces ? &t.faces->styles : nullptr;
        const bool own_bg = hr.face && styles && hr.face < styles->size() && (*styles)[hr.face].has_bg;
        if (hr.highlight)
            for (int li = std::max(first, hr.beg.line); li < last && li <= hr.end.line; ++li) {
                if (!shown(li)) continue;
                const int a = li == hr.beg.line ? hr.beg.col : 0;
                const int b = li == hr.end.line ? hr.end.col : col_count(t.line(li));
                if (b <= a) continue;
                boxes(li, a, b, [&](float bx, float by, float bw) {
                Wash wash{.at = {bx, by}, .size = {bw, lh}, .ink = face::bg_selected, .radius = 3};
                if (own_bg) {
                    const auto x = (*styles)[hr.face].bg;
                    wash.ink = mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
                }
                layers.push_back(wash.view(c));
                });
            }
    }

    // Lisp's right-margin / right-fringe marks, at the text column's right edge
    for (const auto& mk : vp.marks) {
        if (mk.line < first || mk.line >= last || !shown(mk.line)) continue;
        // margin text goes in Lisp's margin areas when the window has them
        // (a left mark without one stays in the gutter, see Gutter)
        if (!mk.right && !(vp.left_margin > 0 && !mk.fringe)) continue;
        // margin text on a side with no margin isn't shown, as in GNU (a left
        // one without a margin still gets the gutter's marker column)
        if (mk.right && !mk.fringe && vp.right_margin == 0) continue;
        const float mw = static_cast<float>(mk.right ? vp.right_margin : vp.left_margin) * cw;
        const float x = mk.right ? (vp.right_margin > 0 && !mk.fringe ? vp_w - mw - 4 : vp_w - 16) : kTextX;
        layers.push_back(LispMark{.look = l, .mark = &mk, .faces = t.faces.get(), .at = {x, row_y(mk.line)},
                                    .width = std::max(14.0f, mk.fringe ? 14.0f : mw), .height = lh}.view(c));
    }

    // bracket colours: the depth each line on screen begins at, counted from
    // the line Lisp said one for (its window's first). Farther than a few
    // screens from it, Lisp's next word is waited for.
    std::vector<int> depth_at;
    if (vp.brackets && last > first && vp.brackets->line < n) {
        constexpr int kFar = 600;
        const int from_line = vp.brackets->line;
        int d = vp.brackets->depth;
        if (from_line <= first && first - from_line <= kFar) {
            for (int li = from_line; li < first; ++li) d = eemacs::core::bracket_levels(t.line(li), t.syntax(li), d);
        } else if (from_line > first && from_line - first <= kFar) {
            for (int li = first; li < from_line; ++li) d -= eemacs::core::bracket_net(t.line(li), t.syntax(li));
            d = std::max(0, d);
        } else {
            d = -1;
        }
        if (d >= 0) {
            depth_at.reserve(static_cast<std::size_t>(last - first));
            for (int li = first; li < last; ++li) {
                depth_at.push_back(d);
                d = eemacs::core::bracket_levels(t.line(li), t.syntax(li), d);
            }
        }
    }
    const auto depth_of = [&](int li) { return depth_at.empty() ? -1 : depth_at[static_cast<std::size_t>(li - first)]; };

    // text: each row is memoized on its content stamp, so a frame rebuilds
    // only rows whose line changed; a hit comes back laid out, and the
    // painter replays its recorded instances (no glyph placement)
    for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
        if (t.line(li).empty() && (!dm || dm->edits(li).empty())) continue;
        const auto* ldm = dm_of(li);
        if (wraps(li)) {   // a row of its own for each part
            const std::string_view s = t.line(li);
            const auto& rows = dm->rows(li);
            for (std::size_t k = 0; k <= rows.next.size(); ++k) {
                const std::size_t a = k == 0 ? 0 : byte_of_col(s, rows.next[k - 1].col);
                const std::size_t b = k < rows.next.size() ? byte_of_col(s, rows.next[k].col) : std::string_view::npos;
                const auto stamp = t.stamp(li);
                const std::uint64_t key = mayag::MemoKey{}
                                              .add(t.doc.id()).add(stamp.id).add(stamp.version).add(ldm ? ldm->line_hash(li) : 0)
                                              .add(t.faces ? t.faces->tick : 0).add(a).add(b)
                                              .add(l.code).add(l.line_h).add(l.inactive_code).add(depth_of(li)).add(std::uint64_t{0x7e57'5678});
                Node part = mayag::memo(key, [&] {
                    return (h(node(TextLine{.look = l, .text = &t, .line = li, .display = ldm, .from = a, .to = b, .depth = depth_of(li)}.view(c))) | height(lh) | align(mayag::Align::center)).build();
                });
                layers.push_back((h(node(std::move(part))) |
                                  absolute(tx + (k ? static_cast<float>(rows.indent) * cw : 0.0f), row_y(li) + static_cast<float>(k) * lh)).build());
            }
            continue;
        }
        // a long line draws only the columns near the view (a minified file is
        // one line of a megabyte), in steps so scrolling reuses the row
        std::size_t from = 0, to = std::string_view::npos;
        float row_x = tx;
        if (const std::string_view s = t.line(li); s.size() > 600) {
            constexpr int kStep = 128;
            const int a = std::max(0, static_cast<int>(vp.left / cw) / kStep * kStep - kStep);
            const int b = a + (static_cast<int>(vp_w / cw) / kStep + 3) * kStep;
            const int ca = ldm ? ldm->buffer_col(li, a) : a, cb = ldm ? ldm->buffer_col(li, b) : b;
            from = byte_of_col(s, ca);
            to = from + byte_of_col(s.substr(from), cb - ca);
            row_x = lcol_x(li, ca);
        }
        const auto stamp = t.stamp(li);
        const std::uint64_t key = mayag::MemoKey{}
                                      .add(t.doc.id()).add(stamp.id).add(stamp.version)
                                      .add(ldm ? ldm->line_hash(li) : 0)   // folds / display strings on it
                                      .add(t.faces ? t.faces->tick : 0)   // Lisp's faces changed: restyle
                                      .add(from).add(to)
                                      .add(l.code).add(l.line_h).add(l.ligatures).add(l.inactive_code).add(depth_of(li)).add(std::uint64_t{0x7e57'1235});
        Node row = mayag::memo(key, [&] {
            return (h(node(TextLine{.look = l, .text = &t, .line = li, .display = ldm, .from = from, .to = to, .depth = depth_of(li)}.view(c))) | height(lh) | align(mayag::Align::center)).build();
        });
        // (all of it hidden, or a picture that takes no columns: nothing to place)
        if (!row.children().empty() && row.children().front().kind() != mayag::NodeKind::text && row.children().front().children().empty()) continue;
        // Lisp's right margin (magit-log's author/date columns) is its own
        // area: the text stops short of it, as in GNU
        if (vp.right_margin > 0) {
            const float text_w = std::max(0.0f, vp_w - static_cast<float>(vp.right_margin) * cw - 4 - row_x);
            layers.push_back((h(node(std::move(row))) | max_size(text_w, lh) | clip | absolute(row_x, row_y(li))).build());
            continue;
        }
        layers.push_back((h(node(std::move(row))) | absolute(row_x, row_y(li))).build());
    }

    // What the language server tags, over the text: code nothing uses under a
    // veil of the window's own colour (it fades, whatever its colours), and
    // what is deprecated struck through.
    for (const auto& tg : tagged)
        boxes(tg.line, tg.beg, tg.end, [&](float x, float y, float w) {
            if (tg.kind == OverlayKind::deprecated)
                layers.push_back(Wash{.at = {x, y + std::round(lh * 0.52f)}, .size = {w, 1}, .ink = face::fade(face::fg_default, 0.7f)}.view(c));
            else if (l.inactive_code < 1.0f)
                layers.push_back(Wash{.at = {x, y}, .size = {w, lh},
                                      .ink = face::fade(selected ? face::bg_window : face::bg_window_dim, 1.0f - l.inactive_code)}.view(c));
        });

    // images (insert-image, put-image, svg.el): drawn where their text was,
    // over as many columns and rows as they need (decoded off the UI thread;
    // until then, an empty frame of their size)
    if (dm)
        for (int li = first; li < last; ++li) {
            if (!shown(li) || !dm_of(li)) continue;
            int shift = 0;
            for (const auto& e : dm->edits(li)) {
                const float x = tx + static_cast<float>(e.beg + shift) * cw;
                shift += e.width - (e.end - e.beg);
                if (!e.image) continue;
                const float iw = e.px_w > 0 ? e.px_w : cw, ih = e.px_h > 0 ? e.px_h : lh;
                layers.push_back(InlineImage{.handle = e.handle, .at = {x, row_y(li)}, .size = {iw, ih}}.view(c));
            }
        }

    // diagnostics: dashed underline + sideline message at the end of the line
    std::vector<int> sidelined;
    for (const auto& d : vp.diagnostics) {
        const int li = d.range.beg.line;
        if (li < first || li >= last) continue;
        const Token tok = severity_token(d.severity);
        const int eol = col_count(t.line(li));
        const int a = std::min(d.range.beg.col, eol);
        const int b = d.range.end.line == li ? std::clamp(d.range.end.col, a + 1, std::max(a + 1, eol)) : std::max(a + 1, eol);
        boxes(li, a, b, [&](float bx, float by, float bw) {
            layers.push_back(Squiggle{.ink = tok, .at = {bx, by + lh - 5}, .width = std::max(cw, bw)}.view(c));
        });
        if (!display.sideline || std::ranges::contains(sidelined, li)) continue;
        if (d.severity == Severity::note) continue;   // "to match this '{'": the mark is enough, the card has the words
        if (vp.completing && li == point.line) continue;   // the word is half typed: the list is what to read
        sidelined.push_back(li);
        const float x = place_on(li, eol).x + 3 * cw, y = place_on(li, eol).y;
        if (x > vp_w - 60) continue;
        layers.push_back((h(node(Sideline{.look = l, .message = d.message, .ink = tok, .max_w = vp_w - x - 8}.view(c))) |
                          absolute(x, y + 2))
                             .build());
    }
    // inline blame: muted, after the cursor line's text, unless a problem's message is there
    if (vp.line_note && vp.line_note->line >= first && vp.line_note->line < last &&
        !std::ranges::contains(sidelined, vp.line_note->line)) {
        const int li = vp.line_note->line;
        const auto eol = place_on(li, col_count(t.line(li)));
        const float x = eol.x + 4 * cw;
        if (x < vp_w - 80)
            layers.push_back((h(node(LineNote{.look = l, .text = vp.line_note->text,
                                              .max_w = std::min(vp_w - x - 8, 60 * cw)}.view(c))) |
                              absolute(x, eol.y))
                                 .build());
    }

    // cursor
    if (point.line >= first && point.line < last) {
        const float x = place_on(point.line, point.col).x, y = place_on(point.line, point.col).y;
        const std::string_view s = t.line(point.line);
        // what is read as one character (a letter and its accents, a flag's two
        // letters, a conjunct) is one for the cursor too: it is on all of it
        int c0 = point.col, c1 = point.col + 1;
        if (const auto* d = dm_of(point.line))
            for (const auto& ed : d->edits(point.line))
                if (ed.own && ed.beg <= point.col && point.col < ed.end) { c0 = ed.beg, c1 = ed.end; break; }
        const std::size_t b = byte_of_col(s, c0);
        std::size_t e = std::min(s.size(), std::max(b, byte_of_col(s, c1)));
        if (e == b && e < s.size()) { ++e; while (e < s.size() && (static_cast<unsigned char>(s[e]) & 0xC0) == 0x80) ++e; }
        const std::string under = e > b && s[b] != '\t' ? std::string(s.substr(b, e - b)) : std::string(" ");
        // a block, an underline and another pane's box are on the character: on
        // all its cells (語, an emoji), and where it is drawn (right-to-left text,
        // where the place a letter is typed at is its other edge)
        const bool bar = l.caret == Look::Caret::bar;   // (a bar is between two characters, in a pane without the keys too)
        mayag::Vec2 at{bar ? snap(x) : x, y};   // a bar is two crisp pixels
        int cells = 1;
        if (!bar && e > b && s[b] != '\t') {
            bool taken = false;
            boxes(point.line, c0, c1, [&](float bx, float by, float bw) {
                if (taken) return;
                taken = true;
                at = {bx, by};
                cells = std::clamp(static_cast<int>(std::lround(bw / cw)), 1, 4);   // (a conjunct of three consonants)
            });
        }
        if (selected || display.cursor)
            layers.push_back(Caret{.look = l, .window = window, .at = at, .under = under, .cells = cells, .selected = selected,
                                   .glow = glow}.view(c));
    }

    if (!pinned.empty())
        layers.push_back(StickyLines{.window = window, .look = l, .text = &t, .display = dm, .lines = pinned,
                                     .width = vp_w, .text_x = tx, .ground = ground}.view(c));

    // the sideways bar, when a line on screen doesn't fit
    if (const float most = std::max(max_left(vp, l), vp.left); most > 0 && display.scroll_bar) {
        const auto [x, w] = side_thumb(vp_w, vp.left, most);
        layers.push_back(SidewaysBar{.window = window, .width = vp_w, .top = vp_h - kSideBar, .thumb_x = x, .thumb_w = w}.view(c));
    }

    // The view node: a scroll viewport only so layout measures its size into
    // `st` (its content is exactly the viewport, so it never scrolls itself);
    // the position is vp.pos, applied above.
    Node body = (z(h_list(std::move(layers)) | size(vp_w, vp_h))
                 | mayag::dsl::scroll(st, mayag::ScrollAxis::vertical) | grow() | min_size(0, 0) | clip |
                 cursor(mayag::CursorShape::text) | on(target::TextArea{window}) |
                 role(mayag::a11y::Role::text_field) | label("buffer"))
                    .build();

    Gutter g{
        .window = window, .look = l, .total_lines = n, .current_line = point.line,
        .first = first, .last = last, .frac = frac, .height_px = vp_h, .numbers = display.numbers,
        .fringe = vp.fringe, .all_new = vp.all_new, .debug = vp.debug ? &*vp.debug : nullptr, .folds = &vp.folds, .diagnostics = &vp.diagnostics, .active = selected, .display = dm,
        .marks = &vp.marks, .faces = t.faces.get(), .left_margin = vp.left_margin,
        .sticky = &pinned, .ground = ground,
    };
    std::vector<Node> cols;
    cols.push_back(g.view(c));
    cols.push_back(std::move(body));
    // the file in miniature: for a file of code, in a pane with room for it
    // (room for it: by the width the text and the map have between them, whichever is drawn now)
    const bool map = l.minimap && display.sticky && n > 1 && vp_w + (*vp.minimap_shown ? Minimap::kWidth : 0.0f) > kMinimapFrom;
    *vp.minimap_shown = map;
    if (map)
        cols.push_back(Minimap{
            .window = window, .look = l, .text = &t,
            .top = vp.pos.top + static_cast<double>(frac / lh), .rows = static_cast<double>(vp_h / lh), .height_px = vp_h,
            .tab = dm ? dm->tab_width() : 4, .point_line = selected ? point.line : -1,
            .diagnostics = &vp.diagnostics, .changes = &vp.fringe, .decorations = &vp.decorations,
            .sel_first = vp.mark ? Range{*vp.mark, point}.ordered().beg.line : -1,
            .sel_last = vp.mark ? Range{*vp.mark, point}.ordered().end.line : -1,
        }.view(c));
    if (display.scroll_bar)
        cols.push_back(ScrollBar{
            .window = window, .look = l, .total_lines = n, .progress = vp.pos.progress(n, lh),
            .diagnostics = &vp.diagnostics, .decorations = &vp.decorations, .changes = &vp.fringe, .height_px = vp_h,
        }.view(c));
    return (h_list(std::move(cols)) | grow() | width(pct(100)) | min_size(0, 0) |
            bg(ground))
        .build();
}

} // namespace eemacs::gui
