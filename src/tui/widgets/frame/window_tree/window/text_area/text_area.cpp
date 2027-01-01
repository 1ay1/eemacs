#include <eemacs/tui/widgets/frame/window_tree/window/text_area/text_area.hpp>

#include <algorithm>
#include <functional>

#include <maya/dsl.hpp>
#include <maya/element/text.hpp>
#include <maya/text/unicode_width.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/lisp_face.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

/// The syntax span covering byte `b` (spans sorted, non-overlapping), or null.
[[nodiscard]] const SynSpan* span_at(std::span<const SynSpan> spans, std::size_t b) noexcept {
    auto it = std::ranges::upper_bound(spans, static_cast<std::uint32_t>(b), {}, &SynSpan::beg);
    if (it == spans.begin()) return nullptr;
    --it;
    return b < std::size_t{it->end} ? &*it : nullptr;
}

/// How the byte at `b` draws: Lisp's face when the span names one, else
/// the syntax class's face.
[[nodiscard]] maya::Style syntax_style(const Text& t, std::span<const SynSpan> spans, std::size_t b) noexcept {
    const SynSpan* sp = span_at(spans, b);
    if (!sp) return style(Face::default_);
    if (const auto* f = lisp_face(t.faces.get(), sp->face)) return style(face_of(sp->syntax)).merge(lisp_style(*f));
    return style(face_of(sp->syntax));
}

[[nodiscard]] bool in(ColSpan s, int c) noexcept { return c >= s.first && c < s.last; }

[[nodiscard]] Face sideline_face(Severity s) noexcept {
    switch (s) {
    case Severity::error: return Face::sideline_error;
    case Severity::warning: return Face::sideline_warning;
    case Severity::note: return Face::sideline_note;
    }
    return Face::sideline_note;
}

} // namespace

Face overlay_face(OverlayKind k) noexcept {
    switch (k) {
    case OverlayKind::search:        return Face::lazy_highlight;
    case OverlayKind::current_match: return Face::match;
    case OverlayKind::paren:         return Face::show_paren_match;
    case OverlayKind::error:         return Face::flymake_error;
    case OverlayKind::warning:       return Face::flymake_warning;
    case OverlayKind::note:          return Face::flymake_note;
    case OverlayKind::cursor:        return Face::cursor;
    case OverlayKind::region:        return Face::region;
    case OverlayKind::occurrence:    return Face::hl_line;
    case OverlayKind::scope:         return Face::hl_line;
    case OverlayKind::face:          return Face::hl_line;
    case OverlayKind::unused:
    case OverlayKind::deprecated:    return Face::shadow;
    }
    return Face::lazy_highlight;
}

Face severity_face(Severity s) noexcept {
    switch (s) {
    case Severity::error: return Face::flymake_error;
    case Severity::warning: return Face::flymake_warning;
    case Severity::note: return Face::flymake_note;
    }
    return Face::flymake_note;
}

Element TextArea::view() const {
    return sized([self = *this](int w, int h) { return self.render(w, h); });
}

Element TextArea::render(int w, int nrows) const {
    const Text& t = *vp.text;
    Gutter g{
        .window = window,
        .first_line = vp.top,
        .rows = nrows,
        .total_lines = t.line_count(),
        .current_line = vp.point.line,
        .numbers = display.numbers,
        .fringe = vp.fringe,
        .active = selected,
        .ix = ix,
    };
    const int gw = g.width();
    const int sw = display.scroll_bar ? 1 : 0;
    const int tw = std::max(1, w - gw - sw);

    std::vector<Element> rows;
    rows.reserve(static_cast<std::size_t>(nrows));
    // folded lines take no row (core's DisplayMap knows which)
    for (int r = 0, li = vp.top; r < nrows; ++r, ++li) {
        if (vp.display && li < t.line_count()) li = vp.display->next_shown(li);
        rows.push_back(line(li, tw));
    }

    using namespace maya::dsl;
    Element text = (v(std::move(rows)) | width(tw) | region(target::TextArea{window})).build();
    if (!display.scroll_bar) return h(g, std::move(text)).build();
    ScrollBar sb{
        .window = window,
        .total = t.line_count(),
        .top = vp.top,
        .rows = nrows,
        .marks = vp.scroll_marks,
        .overlays = vp.decorations,
        .ix = ix,
    };
    return h(g, std::move(text), sb).build();
}

Element TextArea::line(int li, int width) const {
    const Text& t = *vp.text;
    const bool cur_line = li == vp.point.line;
    const maya::Style base = display.hl_line && selected && cur_line ? style(Face::hl_line)
                                                                     : maya::Style{};
    Runs row;
    if (li >= t.line_count()) {
        row.pad(width);
        return std::move(row).element();
    }

    const std::string_view s = t.line(li);
    const auto spans = t.syntax(li);
    const ColSpan region_span = selected && vp.mark ? span_on(Range{*vp.mark, vp.point}, li) : ColSpan{};

    std::vector<std::pair<ColSpan, Face>> decos;
    std::vector<int> carets;   // the other cursors' columns
    struct Ground { ColSpan at; std::uint32_t bg; };
    std::vector<Ground> grounds;   // what Lisp's overlays put behind the text; the widest first, so a mark in one shows
    {   // this line's overlays only: O(log n + k) in the index, whatever its size
        thread_local std::vector<eemacs::core::OverlayOnLine> on;
        vp.decorations.on(li, on);
        for (const auto& o : on) {
            if (o.kind == OverlayKind::cursor) carets.push_back(o.beg);   // no width: drawn as the caret is
            else if (o.kind == OverlayKind::face) {
                const auto* f = lisp_face(t.faces.get(), o.face);
                if (f && f->has_bg) grounds.push_back({ColSpan{o.beg, o.end >= kEol ? kEol : o.end}, f->bg});
            } else decos.emplace_back(ColSpan{o.beg, o.end >= kEol ? kEol : o.end}, overlay_face(o.kind));
        }
    }

    std::ranges::stable_sort(grounds, std::greater{}, [](const Ground& g) { return static_cast<long long>(g.at.last) - g.at.first; });
    const auto grounded = [&](int col) {
        maya::Style st = base;
        for (const Ground& g : grounds)
            if (in(g.at, col)) st = base.merge(lisp_style({.bg = g.bg, .has_bg = true}));
        return st;
    };

    // problems: the word underlined; the worst one on the line goes at its end
    const Diagnostic* worst = nullptr;
    for (const auto& d : vp.diagnostics) {
        if (d.range.beg.line > li || d.range.end.line < li) continue;
        if (const auto sp = span_on(d.range, li); sp.last > sp.first) decos.emplace_back(sp, severity_face(d.severity));
        if (d.range.beg.line == li && (!worst || d.severity < worst->severity)) worst = &d;
    }

    // first trailing-whitespace column
    int trail_from = kEol;
    if (display.trailing_whitespace && !(cur_line && selected)) {
        std::size_t e = s.size();
        while (e > 0 && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
        if (e < s.size()) trail_from = col_count(s.substr(0, e));
    }

    const auto caret_face = selected ? Face::cursor : Face::cursor_inactive;
    // the caret being typed at is the terminal's own cursor, in its shape; any
    // other is painted: bar / underline as an underlined cell (a cell has no
    // thin bar), none: not drawn
    const auto with_caret = [&](maya::Style st, bool point = false) {
        if (point && selected && keys && display.caret != Display::Caret::none)
            return focus_caret(st, display.caret == Display::Caret::bar ? CaretShape::bar
                                   : display.caret == Display::Caret::underline ? CaretShape::underline : CaretShape::block);
        switch (display.caret) {
        case Display::Caret::block: return st + caret_face;
        case Display::Caret::bar:
        case Display::Caret::underline: return st.with_underline();
        case Display::Caret::none: return st;
        }
        return st;
    };
    const auto other_caret = [&](int col) { return std::ranges::find(carets, col) != carets.end(); };
    const auto cell_style = [&](int col, maya::Style syn) {
        maya::Style st = grounds.empty() ? base.merge(syn) : grounded(col).merge(syn);
        if (col >= trail_from) st = st + Face::trailing_whitespace;
        for (const auto& [sp, f] : decos) if (in(sp, col)) st = st + f;
        if (in(region_span, col)) st = st + Face::region;
        if (cur_line && col == vp.point.col) st = with_caret(st, true);
        else if (other_caret(col)) st = with_caret(st);
        return st;
    };

    // Lisp's display strings, overlay strings, prefixes, hidden ranges for
    // this line, in buffer columns: core's DisplayMap, drawn as it says
    const auto edits = vp.display ? vp.display->edits(li) : std::vector<eemacs::core::DisplayMap::LineEdit>{};
    std::size_t ei = 0;

    std::size_t pos = byte_of_col(s, vp.hscroll);
    int col = vp.hscroll;
    int used = 0;
    int own = display_width_to(s, vp.hscroll);   // the cell in the line's own text (tab stops count from it)
    bool truncated = false;
    // the edits starting at `col`: their text shows, a replaced range is skipped
    const auto shown = [&] {
        while (ei < edits.size() && edits[ei].beg <= col) {
            const auto& e = edits[ei++];
            if (e.beg < col) continue;
            if (!e.text.empty()) {
                const auto* f = lisp_face(t.faces.get(), e.face);
                const maya::Style under = grounded(e.beg), st = f ? under.merge(lisp_style(*f)) : under + Face::shadow;
                const std::string txt = ellipsize(e.text, std::max(0, width - used));
                row.add(txt, st);
                used += width_of(txt);
            }
            if (e.end > col) {
                pos = byte_of_col(s, e.end);
                col = e.end;
            }
        }
    };
    while (true) {
        shown();
        if (pos >= s.size()) break;
        const std::size_t start = pos;
        const char32_t cp = maya::decode_utf8(s, pos);
        const int cw = std::max(1, cells_at(cp, own));
        if (used + cw > width - 1 && pos < s.size()) { truncated = true; break; }
        if (used + cw > width) { truncated = true; break; }
        // a caret on a tab is one cell of it, as in every editor
        const auto st = cell_style(col, syntax_style(t, spans, start));
        if (cp == U'\t') {
            row.add(" ", st);
            const bool caret = (cur_line && col == vp.point.col) || other_caret(col);
            for (int i = 1; i < cw; ++i) row.add(" ", caret ? base : st);
        } else {
            row.add(s.substr(start, pos - start), st);
        }
        used += cw;
        own += cw;
        ++col;
    }

    if (truncated || used > width) {
        row.pad_to(width - 1, base);
        row.add(glyph::trunc_mark, base + Face::continuation);
        return std::move(row).element();
    }

    // past end of line: cursor cell, region-to-EOL extension, fill column
    const maya::Style tail = grounded(kEol - 1);
    const int eol_col = col;
    if (cur_line && vp.point.col >= eol_col && used < width) {
        const int gap = std::min(vp.point.col - eol_col, width - used - 1);
        row.pad(gap, in(region_span, eol_col) ? base + Face::region : base);
        row.add(" ", with_caret(base, true));
        used += gap + 1;
    } else if (other_caret(eol_col) && used < width) {
        row.add(" ", with_caret(region_span.last == kEol ? base + Face::region : base));
        ++used;
    } else if (region_span.last == kEol && used < width) {
        row.add(" ", base + Face::region);   // the newline is in the region
        ++used;
    }
    // inline problem (sideline): after the code with a gap, when there's room for it
    if (display.sideline && worst) {
        const int start = used + 3;
        const int room = width - start;
        if (room >= 12) {
            const std::string text = ellipsize(std::string(glyph::bullet) + " " + worst->message, room);
            row.pad_to(start, tail);
            row.add(text, tail + sideline_face(worst->severity));
            used = start + width_of(text);
        }
    }
    if (display.fill_column) {
        const int fc = *display.fill_column - vp.hscroll;
        if (fc >= used && fc < width) {
            row.pad_to(fc, tail);
            row.add(glyph::vbar, tail + Face::fill_column_indicator);
        }
    }
    row.pad_to(width, tail);
    return std::move(row).element();
}

Pos TextArea::pos_at(const Text& t, int top, int hscroll, Cell local) noexcept {
    if (t.line_count() == 0) return {};
    const int li = std::clamp(top + local.y, 0, t.line_count() - 1);
    const std::string_view s = t.line(li);
    const int col = std::min(col_at_display(s, hscroll, std::max(0, local.x)), col_count(s));
    return {li, col};
}

Pos TextArea::pos_at(const Viewport& vp, Cell local) noexcept {
    const Text& t = *vp.text;
    if (!vp.display || vp.display->empty() || t.line_count() == 0) return pos_at(t, vp.top, vp.hscroll, local);
    // the lines folded away took no row (render() counts them the same)
    int li = vp.top;
    for (int r = 0; li < t.line_count(); ++r, ++li) {
        li = vp.display->next_shown(li);
        if (r >= local.y) break;
    }
    li = std::clamp(li, 0, t.line_count() - 1);
    const auto edits = vp.display->edits(li);
    if (edits.empty()) return {li, std::min(col_at_display(t.line(li), vp.hscroll, std::max(0, local.x)), col_count(t.line(li)))};
    // the line as line() lays it out: Lisp's strings, and the text between them
    const std::string_view s = t.line(li);
    std::size_t pos = byte_of_col(s, vp.hscroll), ei = 0;
    int col = vp.hscroll, used = 0, own = display_width_to(s, vp.hscroll);
    while (true) {
        while (ei < edits.size() && edits[ei].beg <= col) {
            const auto& e = edits[ei++];
            if (e.beg < col) continue;
            used += width_of(e.text);
            if (local.x < used) return {li, col};   // on the string: where it stands
            if (e.end > col) pos = byte_of_col(s, e.end), col = e.end;
        }
        if (pos >= s.size()) return {li, col_count(s)};
        const int cw = std::max(1, cells_at(maya::decode_utf8(s, pos), own));
        if (local.x < used + cw) return {li, col};
        used += cw, own += cw, ++col;
    }
}

std::optional<Cell> TextArea::cursor_offset(const Viewport& vp, Extent area) noexcept {
    const int y = vp.point.line - vp.top;
    if (y < 0 || y >= area.h) return std::nullopt;
    const std::string_view s = vp.text->line(vp.point.line);
    const int x = display_width_to(s, vp.point.col) - display_width_to(s, vp.hscroll) +
                  std::max(0, vp.point.col - col_count(s));
    if (x < 0 || x >= area.w) return std::nullopt;
    return Cell{x, y};
}

} // namespace eemacs::tui
