#include <eemacs/tui/frame/window_tree/window/text_area/text_area.hpp>

#include <algorithm>

#include <maya/dsl.hpp>
#include <maya/element/text.hpp>
#include <maya/text/unicode_width.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

/// Face of the syntax span covering byte `b` (spans sorted, non-overlapping).
[[nodiscard]] Face syntax_at(std::span<const SynSpan> spans, std::size_t b) noexcept {
    auto it = std::ranges::upper_bound(spans, static_cast<std::uint32_t>(b), {}, &SynSpan::beg);
    if (it == spans.begin()) return Face::default_;
    --it;
    return b < std::size_t{it->end} ? face_of(it->syntax) : Face::default_;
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
    for (int r = 0; r < nrows; ++r) rows.push_back(line(vp.top + r, tw));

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
    {   // this line's overlays only: O(log n + k) in the index, whatever its size
        thread_local std::vector<eemacs::core::OverlayOnLine> on;
        vp.decorations.on(li, on);
        for (const auto& o : on)
            decos.emplace_back(ColSpan{o.beg, o.end >= kEol ? kEol : o.end}, overlay_face(o.kind));
    }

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

    const auto cell_style = [&](int col, Face syn) {
        maya::Style st = base + syn;
        if (col >= trail_from) st = st + Face::trailing_whitespace;
        for (const auto& [sp, f] : decos) if (in(sp, col)) st = st + f;
        if (in(region_span, col)) st = st + Face::region;
        if (cur_line && col == vp.point.col)
            st = st + (selected ? Face::cursor : Face::cursor_inactive);
        return st;
    };

    std::size_t pos = byte_of_col(s, vp.hscroll);
    int col = vp.hscroll;
    int used = 0;
    bool truncated = false;
    while (pos < s.size()) {
        const std::size_t start = pos;
        const char32_t cp = maya::decode_utf8(s, pos);
        const int cw = cp == U'\t' ? 1 : std::max(1, maya::unicode::char_width(cp));
        if (used + cw > width - 1 && pos < s.size()) { truncated = true; break; }
        if (used + cw > width) { truncated = true; break; }
        const std::string_view glyph = cp == U'\t' ? std::string_view(" ") : s.substr(start, pos - start);
        row.add(glyph, cell_style(col, syntax_at(spans, start)));
        used += cw;
        ++col;
    }

    if (truncated) {
        row.pad_to(width - 1, base);
        row.add(glyph::trunc_mark, base + Face::continuation);
        return std::move(row).element();
    }

    // past end of line: cursor cell, region-to-EOL extension, fill column
    const int eol_col = col;
    if (cur_line && vp.point.col >= eol_col && used < width) {
        const int gap = std::min(vp.point.col - eol_col, width - used - 1);
        row.pad(gap, in(region_span, eol_col) ? base + Face::region : base);
        row.add(" ", base + (selected ? Face::cursor : Face::cursor_inactive));
        used += gap + 1;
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
            row.pad_to(start, base);
            row.add(text, base + sideline_face(worst->severity));
            used = start + width_of(text);
        }
    }
    if (display.fill_column) {
        const int fc = *display.fill_column - vp.hscroll;
        if (fc >= used && fc < width) {
            row.pad_to(fc, base);
            row.add(glyph::vbar, base + Face::fill_column_indicator);
        }
    }
    row.pad_to(width, base);
    return std::move(row).element();
}

Pos TextArea::pos_at(const Text& t, int top, int hscroll, Cell local) noexcept {
    if (t.line_count() == 0) return {};
    const int li = std::clamp(top + local.y, 0, t.line_count() - 1);
    const std::string_view s = t.line(li);
    const int col = std::min(col_at_display(s, hscroll, std::max(0, local.x)), col_count(s));
    return {li, col};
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
