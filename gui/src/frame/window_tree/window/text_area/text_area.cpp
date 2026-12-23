#include <eemacs/gui/frame/window_tree/window/text_area/text_area.hpp>

#include <algorithm>
#include <cmath>

#include <eemacs/core/display.hpp>
#include <eemacs/gui/core/target.hpp>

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
    }
    return face::lazy_highlight;
}

[[nodiscard]] int indent_of(std::string_view s) noexcept {
    int n = 0;
    for (char ch : s) {
        if (ch == ' ') ++n;
        else if (ch == '\t') n += 4;
        else return n;
    }
    return -1;   // blank line
}

/// One line, as a row of coloured runs: by Lisp's face where a run names
/// one (magit, org, dired, propertize ...), else by syntax class.
[[nodiscard]] Node line_runs(const Text& t, int li, const Look& l, Token base, const eemacs::core::DisplayMap* dm) {
    const std::string_view s = t.line(li);
    const auto spans = t.syntax(li);
    std::vector<Node> runs;
    const auto styled = [&](std::size_t a, std::size_t b, const eemacs::core::FaceStyle& fs, Token fallback) {
        if (b <= a) return;
        std::string seg;
        for (char ch : s.substr(a, b - a)) seg += ch == '\t' ? std::string("    ") : std::string(1, ch);
        auto run = text_owned(std::move(seg)) | font(l.code) | monospace | no_ligatures | clip_text;
        auto rgb = [](std::uint32_t x) {
            return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
        };
        run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(fallback);
        if (fs.bold) run = std::move(run) | bold;
        if (fs.italic) run = std::move(run) | italic;
        if (fs.underline) run = std::move(run) | underline;
        if (fs.strike) run = std::move(run) | strikethrough;
        if (fs.has_bg) runs.push_back((h(node(std::move(run).build())) | bg(rgb(fs.bg))).build());
        else runs.push_back(std::move(run).build());
    };
    const auto push = [&](std::size_t a, std::size_t b, Token tok, bool italic_) {
        if (b <= a) return;
        std::string seg;
        for (char ch : s.substr(a, b - a)) seg += ch == '\t' ? std::string("    ") : std::string(1, ch);
        auto run = text_owned(std::move(seg)) | font(l.code) | monospace | no_ligatures | clip_text | fg(tok);
        runs.push_back(italic_ ? (std::move(run) | italic).build() : std::move(run).build());
    };
    const auto* styles = t.faces ? &t.faces->styles : nullptr;
    // the buffer's text in [a, b): its syntax / face runs
    const auto text_runs = [&](std::size_t a, std::size_t b) {
        std::size_t at = a;
        for (const auto& sp : spans) {
            const std::size_t sb = std::max<std::size_t>(sp.beg, a), se = std::min<std::size_t>({sp.end, s.size(), b});
            if (se <= sb) continue;
            if (sb > at) push(at, sb, base, false);
            if (sp.face && styles && sp.face < styles->size()) styled(sb, se, (*styles)[sp.face], token_of(sp.syntax));
            else push(sb, se, token_of(sp.syntax), sp.syntax == Syn::comment);
            at = se;
        }
        if (at < b) push(at, b, base, false);
    };
    // what the window shows instead: folds' ellipses, display strings,
    // overlay before/after strings, in the shadow face unless they name one
    const auto shown_text = [&](const eemacs::core::DisplayMap::LineEdit& e) {
        if (e.text.empty()) return;
        std::string seg = e.text;
        if (e.face && styles && e.face < styles->size()) {
            auto run = text_owned(std::move(seg)) | font(l.code) | monospace | no_ligatures | clip_text;
            const auto& fs = (*styles)[e.face];
            auto rgb = [](std::uint32_t x) {
                return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
            };
            run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(face::fg_faint);
            if (fs.bold) run = std::move(run) | bold;
            if (fs.italic) run = std::move(run) | italic;
            if (fs.underline) run = std::move(run) | underline;
            if (fs.has_bg) runs.push_back((h(node(std::move(run).build())) | bg(rgb(fs.bg))).build());
            else runs.push_back(std::move(run).build());
        } else {
            runs.push_back((text_owned(std::move(seg)) | font(l.code) | monospace | no_ligatures | clip_text | fg(face::fg_faint)).build());
        }
    };
    std::size_t at = 0;
    if (dm)
        for (const auto& e : dm->edits(li)) {
            const std::size_t eb = byte_of_col(s, e.beg), ee = byte_of_col(s, e.end);
            text_runs(at, eb);
            if (e.image)   // the picture is its own layer (TextArea::view): keep its columns
                runs.push_back((box() | size(static_cast<float>(e.width) * l.cell_w, l.line_h)).build());
            else
                shown_text(e);
            at = std::max(at, ee);
        }
    text_runs(at, s.size());
    return h_list(std::move(runs)).build();
}

} // namespace

Pos TextArea::pos_at(const Text& t, const eemacs::core::LineScroll& s, const Look& l, mayag::Vec2 local,
                     const eemacs::core::DisplayMap* dm, int left_margin) noexcept {
    if (t.line_count() == 0) return {};
    int li = std::clamp(s.line_at(local.y, l.line_h), 0, t.line_count() - 1);
    if (dm) {
        // rows skip folded lines and span tall ones: walk the shown lines from the top
        int row = std::max(0, li - s.top);
        li = dm->next_shown(std::clamp(s.top, 0, t.line_count() - 1));
        row -= dm->extra_rows(li);
        while (row > 0 && li + 1 < t.line_count()) {
            li = dm->next_shown(li + 1);
            row -= 1 + dm->extra_rows(li);
        }
        li = std::min(li, t.line_count() - 1);
    }
    int col = static_cast<int>(std::round((local.x - kTextX - static_cast<float>(left_margin) * l.cell_w) / l.cell_w));
    if (dm) col = dm->buffer_col(li, std::max(0, col));
    return {li, std::clamp(col, 0, col_count(t.line(li)))};
}

float TextArea::view_height(const Viewport& vp) noexcept {
    return vp.scroll && vp.scroll->viewport.y > 0 ? vp.scroll->viewport.y : 600.0f;
}

void TextArea::scroll(Viewport& vp, float dy, const Look& l) noexcept {
    vp.pos.by(dy, l.line_h, vp.text->line_count());
}

void TextArea::center_on(Viewport& vp, int line, const Look& l) noexcept {
    const int above = static_cast<int>(view_height(vp) / 3 / std::max(1.0f, l.line_h));
    vp.pos.to(std::max(0, line - above), vp.text->line_count());
}

void TextArea::reveal(Viewport& vp, const Look& l) noexcept {
    const int rows = std::max(1, static_cast<int>(view_height(vp) / std::max(1.0f, l.line_h)));
    vp.pos.reveal(vp.point.line, rows, vp.text->line_count());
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
    if (vp.display) last = std::min(n, last + vp.display->hidden_in(first, n));
    // Lisp's display map: folded lines take no row, and display/overlay
    // strings move the columns after them
    const auto* dm = vp.display.get();
    const auto row_y = [&](int line) {
        // folded lines take no row; a line with a tall image takes several
        const int hid = dm ? dm->hidden_in(first, line) - dm->extra_in(first, line) : 0;
        return static_cast<float>(line - first - hid) * lh - frac;
    };
    const auto shown = [&](int line) { return !dm || !dm->hidden(line); };
    const auto lcol_x = [&](int line, int col) {
        return tx + static_cast<float>(dm ? dm->display_col(line, col) : col) * cw;
    };
    const auto col_x = [&](int col) { return tx + static_cast<float>(col) * cw; };
    const Pos point = vp.point;
    std::vector<Node> layers;

    // hl-line
    if (display.hl_line && selected && point.line >= first && point.line < last)
        layers.push_back((box() | size(vp_w, lh) | bg(face::hl_line) | absolute(0, row_y(point.line))).build());

    // fill-column rule
    if (display.fill_column)
        layers.push_back((box() | size(1, vp_h) | bg(face::fill_column) |
                          absolute(col_x(*display.fill_column), 0)).build());

    // indent guides (the guide of the block containing point is brighter)
    if (display.indent_guides) {
        int carry = 0;
        const int cur_indent = std::max(0, indent_of(t.line(point.line)));
        for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
            int ind = indent_of(t.line(li));
            if (ind < 0) ind = carry; else carry = ind;
            for (int g = 4; g < ind + 1 && g <= 64; g += 4) {
                if (g > ind - 1 && indent_of(t.line(li)) >= 0) break;
                const bool hot = selected && g == (cur_indent / 4) * 4 && std::abs(li - point.line) < 40;
                layers.push_back((box() | size(1, lh) | bg(face::fade(face::fg_default, hot ? 0.16f : 0.06f)) |
                                  absolute(col_x(g - 4) + cw * 0.5f, row_y(li))).build());
            }
        }
    }

    // search / paren highlights: each visible line asks the index for its own
    {
        std::vector<eemacs::core::OverlayOnLine> on;
        for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
            vp.decorations.on(li, on);
            if (on.empty()) continue;
            const int cols = col_count(t.line(li));
            for (const auto& o : on) {
                if (o.kind == OverlayKind::cursor) {   // another cursor: a bar like the caret
                    layers.push_back((box() | size(2, lh - 2) | radius(corner(1)) | bg(face::cursor) |
                                      absolute(lcol_x(li, o.beg) - 1, row_y(li) + 1)).build());
                    continue;
                }
                if (o.kind == OverlayKind::region) {   // its selection, drawn as the region is
                    const int b = std::min(o.end, cols + 1);
                    if (b <= o.beg) continue;
                    layers.push_back((box() | size(lcol_x(li, b) - lcol_x(li, o.beg), lh) | radius(corner(4)) |
                                      bg(selected ? face::region : face::region_dim) | absolute(lcol_x(li, o.beg), row_y(li))).build());
                    continue;
                }
                const int b = std::min(o.end, cols);
                if (b <= o.beg) continue;
                layers.push_back((box() | size(lcol_x(li, b) - lcol_x(li, o.beg) + 2, lh - 2) | radius(corner(3)) |
                                  bg(highlight_token(o.kind)) | absolute(lcol_x(li, o.beg) - 1, row_y(li) + 1)).build());
            }
        }
    }

    // region: one rounded rect per line, extending one cell past EOL when the
    // newline is selected (so a multi-line region reads as a block)
    if (vp.mark) {
        const Range r{*vp.mark, point};
        for (int li = std::max(first, r.ordered().beg.line); li < last && li <= r.ordered().end.line; ++li) {
            if (!shown(li)) continue;
            const ColSpan sp = span_on(r, li);
            if (sp.empty()) continue;
            const int eol = col_count(t.line(li));
            const int b = sp.last == kEol ? eol + 1 : std::min(sp.last, eol + 1);
            layers.push_back((box() | size(lcol_x(li, b) - lcol_x(li, sp.first), lh) | radius(corner(4)) |
                              bg(selected ? face::region : face::region_dim) | absolute(lcol_x(li, sp.first), row_y(li)))
                                 .build());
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
            if (dm)
                for (const auto& ed : dm->edits(li))
                    if (ed.end > a || (ed.beg == ed.end && ed.beg >= a && ed.width > 0)) a = std::max(a, ed.end);
            if (a >= b) continue;
            layers.push_back((box() | size(static_cast<float>(b - a) * cw, lh - 4) | radius(corner(2)) | bg(face::trailing_ws) |
                              absolute(lcol_x(li, a), row_y(li) + 2)).build());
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
                auto box_ = box() | size(lcol_x(li, b) - lcol_x(li, a), lh) | radius(corner(3)) | absolute(lcol_x(li, a), row_y(li));
                if (own_bg) {
                    const auto x = (*styles)[hr.face].bg;
                    layers.push_back((std::move(box_) | bg(mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8),
                                                                        static_cast<std::uint8_t>(x)))).build());
                } else {
                    layers.push_back((std::move(box_) | bg(face::bg_selected)).build());
                }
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
        layers.push_back((h(mark_node(mk, t.faces.get(), l, std::max(14.0f, mk.fringe ? 14.0f : mw), lh)) |
                          absolute(x, row_y(mk.line))).build());
    }

    // text: each row is memoized on its content stamp, so a frame rebuilds
    // only rows whose line changed; a hit comes back laid out, and the
    // painter replays its recorded instances (no glyph placement)
    for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
        if (t.line(li).empty() && (!dm || dm->edits(li).empty())) continue;
        const auto stamp = t.stamp(li);
        const std::uint64_t key = mayag::MemoKey{}
                                      .add(t.doc.id()).add(stamp.id).add(stamp.version)
                                      .add(dm ? dm->line_hash(li) : 0)   // folds / display strings on it
                                      .add(t.faces ? t.faces->tick : 0)   // Lisp's faces changed: restyle
                                      .add(l.code).add(l.line_h).add(std::uint64_t{0x7e57'1234});
        Node row = mayag::memo(key, [&] {
            return (h(node(line_runs(t, li, l, face::fg_default, dm))) | height(lh) | align(mayag::Align::center)).build();
        });
        // Lisp's right margin (magit-log's author/date columns) is its own
        // area: the text stops short of it, as in GNU
        if (vp.right_margin > 0) {
            const float text_w = std::max(0.0f, vp_w - static_cast<float>(vp.right_margin) * cw - 4 - tx);
            layers.push_back((h(node(std::move(row))) | max_size(text_w, lh) | clip | absolute(tx, row_y(li))).build());
            continue;
        }
        layers.push_back((h(node(std::move(row))) | absolute(tx, row_y(li))).build());
    }

    // images (insert-image, put-image, svg.el): drawn where their text was,
    // over as many columns and rows as they need (decoded off the UI thread;
    // until then, an empty frame of their size)
    if (dm)
        for (int li = first; li < last; ++li) {
            if (!shown(li)) continue;
            int shift = 0;
            for (const auto& e : dm->edits(li)) {
                const float x = tx + static_cast<float>(e.beg + shift) * cw;
                shift += e.width - (e.end - e.beg);
                if (!e.image) continue;
                const float iw = e.px_w > 0 ? e.px_w : cw, ih = e.px_h > 0 ? e.px_h : lh;
                if (e.handle)
                    layers.push_back((image(e.handle) | size(iw, ih) | absolute(x, row_y(li))).build());
                else
                    layers.push_back((box() | size(iw, ih) | radius(corner(3)) | bg(face::fade(face::fg_default, 0.06f)) |
                                      absolute(x, row_y(li))).build());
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
        layers.push_back((box() | size(static_cast<float>(b - a) * cw, 2) | border(1, tok) | dashed(3, 2) |
                          absolute(lcol_x(li, a), row_y(li) + lh - 3)).build());
        if (!display.sideline || std::ranges::contains(sidelined, li)) continue;
        sidelined.push_back(li);
        const float x = lcol_x(li, eol) + 3 * cw;
        if (x > vp_w - 60) continue;
        layers.push_back((h(box() | size(6, 6) | radius(3) | bg(tok),
                            text_owned(d.message) | font(l.ui_small) | fg(tok) | ellipsis | shrink() | min_size(0, 0))
                          | gap(6) | pad(1, 8) | radius(corner(5)) | bg(face::fade(tok, 0.12f)) | height(lh - 4) | clip |
                          align(mayag::Align::center) | max_size(vp_w - x - 8, lh) | absolute(x, row_y(li) + 2))
                             .build());
    }
    // inline blame: muted, after the cursor line's text, unless a problem's message is there
    if (vp.line_note && vp.line_note->line >= first && vp.line_note->line < last &&
        !std::ranges::contains(sidelined, vp.line_note->line)) {
        const int li = vp.line_note->line;
        const float x = lcol_x(li, col_count(t.line(li))) + 4 * cw;
        if (x < vp_w - 80)
            layers.push_back((h(text_owned(vp.line_note->text) | font(l.ui_small) | fg(face::fade(face::fg_default, 0.30f)) |
                                ellipsis | shrink() | min_size(0, 0)) |
                              align(mayag::Align::center) | height(lh) | max_size(std::min(vp_w - x - 8, 60 * cw), lh) | clip |
                              absolute(x, row_y(li)))
                                 .build());
    }

    // cursor
    if (point.line >= first && point.line < last) {
        const float x = lcol_x(point.line, point.col), y = row_y(point.line);
        const std::string_view s = t.line(point.line);
        const std::size_t b = byte_of_col(s, point.col);
        std::size_t e = b;
        if (e < s.size()) { ++e; while (e < s.size() && (static_cast<unsigned char>(s[e]) & 0xC0) == 0x80) ++e; }
        const std::string under = e > b && s[b] != '\t' ? std::string(s.substr(b, e - b)) : std::string(" ");
        if (selected && l.caret == Look::Caret::none) {
            // cursor-type nil: nothing drawn, but popups at point still anchor here
            layers.push_back((box() | size(cw, lh) | absolute(x, y) | on(target::Cursor{window})).build());
        } else if (selected && l.caret == Look::Caret::bar) {
            layers.push_back((box() | size(2, lh - 2) | radius(corner(1)) | bg(face::cursor) | transition() |
                              absolute(x - 1, y + 1) | on(target::Cursor{window}))
                                 .build());
        } else if (selected && l.caret == Look::Caret::underline) {
            layers.push_back((box() | size(cw, 2) | radius(corner(1)) | bg(face::cursor) | transition() |
                              absolute(x, y + lh - 3) | on(target::Cursor{window}))
                                 .build());
        } else if (selected) {
            layers.push_back((h(text_owned(under) | font(l.code) | monospace | no_ligatures | fg(face::bg_window)) |
                              size(cw, lh) | center | radius(corner(2)) | bg(face::cursor) | transition() |
                              absolute(x, y) | on(target::Cursor{window}))
                                 .build());
        } else if (display.cursor) {
            layers.push_back((box() | size(cw, lh) | radius(corner(2)) | border(1.5f, face::fade(face::cursor, 0.7f)) |
                              transition() | absolute(x, y) | on(target::Cursor{window}))
                                 .build());
        }
        // the caret's node only anchors popups: a press on it is a press in the
        // text (else a drag from point, or a double click's second press, was lost)
        if (selected || display.cursor)
            layers.push_back((box() | size(cw, lh) | absolute(x, y) | on(target::TextArea{window})).build());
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
        .fringe = vp.fringe, .diagnostics = &vp.diagnostics, .active = selected, .display = dm,
        .marks = &vp.marks, .faces = t.faces.get(), .left_margin = vp.left_margin,
    };
    std::vector<Node> cols;
    cols.push_back(g.view(c));
    cols.push_back(std::move(body));
    if (display.scroll_bar)
        cols.push_back(ScrollBar{
            .window = window, .look = l, .total_lines = n, .progress = vp.pos.progress(n, lh),
            .diagnostics = &vp.diagnostics, .decorations = &vp.decorations, .height_px = vp_h,
        }.view(c));
    return (h_list(std::move(cols)) | grow() | width(pct(100)) | min_size(0, 0) |
            bg(!display.cursor && !selected ? face::bg_popup : selected ? face::bg_window : face::bg_window_dim))
        .build();
}

} // namespace eemacs::gui
