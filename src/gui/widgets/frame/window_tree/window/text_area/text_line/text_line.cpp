#include <eemacs/gui/widgets/frame/window_tree/window/text_area/text_line/text_line.hpp>

#include <algorithm>

#include <eemacs/core/brackets.hpp>
#include <eemacs/core/display.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace {
/// A character of the line as drawn: one that only moves a printer's head
/// (a carriage return, a form feed: a binary file is full of them) is a dot
/// in its cell, or the shaper would start rows of its own inside the line.
[[nodiscard]] std::string shown(char ch) {
    const auto u = static_cast<unsigned char>(ch);
    return u < 0x20 || u == 0x7F ? std::string("\u00B7") : std::string(1, ch);
}
/// Text as drawn: a soft hyphen is a hyphen in its cell, as Emacs shows it, and
/// U+0080..9F are control characters as those below the space are (no font
/// draws any: they had no width, and what follows stood a cell to the left).
[[nodiscard]] std::string shown(std::string_view s, std::size_t tab_cells) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\t') out.append(tab_cells, ' ');
        else if (s.substr(i).starts_with("\u00AD")) out += '-', ++i;
        else if (s[i] == '\xC2' && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) < 0xA0) out += "\u00B7", ++i;
        else out += shown(s[i]);
    }
    return out;
}
} // namespace

Node TextLine::view(const Ctx&) const {
    using namespace mayag::dsl;
    using Token = mayag::var::Token;
    const Text& t = *text;
    const int li = line;
    const Look& l = look;
    const eemacs::core::DisplayMap* dm = display;
    const std::string_view s = t.line(li);
    const std::size_t upto = std::min(to, s.size());   // the bytes to draw: of a long line, what is on screen
    const auto spans = t.syntax(li);
    std::vector<Node> runs;
    // Runs with a background, side by side in one colour, share ONE rect the
    // row's height: cell by cell (a terminal program's panel) each rect's
    // soft edge let the window show through, as a grid of seams.
    std::vector<Node> washed;
    std::uint32_t wash = 0;
    const auto flush = [&] {
        if (washed.empty()) return;
        runs.push_back((h_list(std::move(washed)) | height(l.line_h) | align(mayag::Align::center) |
                        bg(mayag::rgb8(static_cast<std::uint8_t>(wash >> 16), static_cast<std::uint8_t>(wash >> 8), static_cast<std::uint8_t>(wash))))
                           .build());
        washed.clear();
    };
    const auto on_bg = [&](Node run, std::uint32_t colour) {
        if (!washed.empty() && wash != colour) flush();
        wash = colour;
        washed.push_back(std::move(run));
    };
    const auto plain = [&](Node run) { flush(); runs.push_back(std::move(run)); };
    std::size_t tab_cells = 4;   // what the tab being drawn covers
    // Inside a right-to-left piece a run is shaped as one: between two marks
    // of that direction, so a bracket or a comma that is a run of its own (its
    // colour) is turned round and mirrored as within the words around it.
    bool rtl = false;
    const auto directed = [&](std::string seg) { return rtl ? "\u200F" + seg + "\u200F" : seg; };
    // bracket colours: three, in turn, by how deep the bracket is nested
    std::vector<eemacs::core::BracketAt> brackets;
    if (depth >= 0) (void)eemacs::core::bracket_levels(s, spans, depth, &brackets);
    const auto level_ink = [](int level) {
        static constexpr Token kInk[] = {face::fg_warning, face::fl_keyword, face::fl_function};
        return kInk[level % 3];
    };
    std::size_t bi = 0;   // (runs come left to right)
    /// [a, b) in pieces: `piece(a, b)` for what is between brackets, `bracket(at, ink)` for each.
    const auto split = [&](std::size_t a, std::size_t b, auto&& piece, auto&& bracket) {
        while (bi < brackets.size() && brackets[bi].byte < a) ++bi;
        for (; bi < brackets.size() && brackets[bi].byte < b; ++bi) {
            const std::size_t at = brackets[bi].byte;
            if (at > a) piece(a, at);
            bracket(at, level_ink(brackets[bi].level));
            a = at + 1;
        }
        if (b > a) piece(a, b);
    };
    const auto styled = [&](std::size_t a, std::size_t b, const eemacs::core::FaceStyle& fs, Token fallback, bool comment) {
        if (b <= a) return;
        const auto one = [&](std::size_t x, std::size_t y, const Token* ink) {
            std::string seg = shown(s.substr(x, y - x), tab_cells);
            auto run = text_owned(directed(std::move(seg))) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text;
            auto rgb = [](std::uint32_t c) {
                return mayag::rgb8(static_cast<std::uint8_t>(c >> 16), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c));
            };
            run = ink ? std::move(run) | fg(*ink) : fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(fallback);
            if (fs.bold) run = std::move(run) | bold;
            if (!ink && (fs.italic || (comment && !fs.has_fg))) run = std::move(run) | italic;
            if (fs.underline) run = std::move(run) | underline;
            if (fs.strike) run = std::move(run) | strikethrough;
            if (fs.dim) run = std::move(run) | opacity(l.inactive_code);
            if (fs.has_bg) on_bg(std::move(run).build(), fs.bg);
            else plain(std::move(run).build());
        };
        // (a run with a background is a program's panel or a mark: its text is one piece)
        if (fs.has_bg || brackets.empty()) { one(a, b, nullptr); return; }
        split(a, b, [&](std::size_t x, std::size_t y) { one(x, y, nullptr); },
              [&](std::size_t at, Token ink) { one(at, at + 1, &ink); });
    };
    const auto run_of = [&](std::size_t a, std::size_t b, Token tok, bool italic_) {
        std::string seg = shown(s.substr(a, b - a), tab_cells);
        auto run = text_owned(directed(std::move(seg))) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text | fg(tok);
        plain(italic_ ? (std::move(run) | italic).build() : std::move(run).build());
    };
    const auto push = [&](std::size_t a, std::size_t b, Token tok, bool italic_) {
        if (b <= a) return;
        split(a, b, [&](std::size_t x, std::size_t y) { run_of(x, y, tok, italic_); },
              [&](std::size_t at, Token ink) { run_of(at, at + 1, ink, false); });
    };
    const auto* styles = t.faces ? &t.faces->styles : nullptr;
    // the buffer's text in [a, b): its syntax / face runs
    const auto text_runs = [&](std::size_t a, std::size_t b) {
        std::size_t at = a;
        for (const auto& sp : spans) {
            const std::size_t sb = std::max<std::size_t>(sp.beg, a), se = std::min<std::size_t>({sp.end, s.size(), b});
            if (se <= sb) continue;
            if (sb > at) push(at, sb, base, false);
            if (sp.face && styles && sp.face < styles->size()) styled(sb, se, (*styles)[sp.face], token_of(sp.syntax), sp.syntax == Syn::comment);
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
        if (seg.starts_with("...") && !e.face) {   // a fold: a chip its three cells wide, as Zed marks one
            flush();
            runs.push_back((h(h(text_owned(std::string("\u22ef")) | font(l.code) | fg(face::fg_dim) | line_height(1.0f)) | size(3 * l.cell_w - 4, l.line_h - 6) | center |
                              radius(corner(4)) | bg(face::fade(face::fg_default, 0.10f))) |
                            size(3 * l.cell_w, l.line_h) | center).build());
            seg.erase(0, 3);   // (what closes the block, from the fold's last line)
            if (!seg.empty())
                plain((text_owned(std::move(seg)) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text | fg(face::fl_punctuation)).build());
            return;
        }
        if (e.face && styles && e.face < styles->size()) {
            auto run = text_owned(std::move(seg)) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text;
            const auto& fs = (*styles)[e.face];
            auto rgb = [](std::uint32_t x) {
                return mayag::rgb8(static_cast<std::uint8_t>(x >> 16), static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x));
            };
            run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(fs.has_bg ? face::fg_default : face::fg_faint);   // (one on a ground of its own is to be read)
            if (fs.bold) run = std::move(run) | bold;
            if (fs.italic) run = std::move(run) | italic;
            if (fs.underline) run = std::move(run) | underline;
            if (fs.has_bg) on_bg(std::move(run).build(), fs.bg);
            else plain(std::move(run).build());
        } else {
            plain((text_owned(std::move(seg)) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text | fg(face::fg_faint)).build());
        }
    };
    // [lo, hi) of the line: its text, and what the window shows in it
    const auto emit = [&](std::size_t lo, std::size_t hi) {
        std::size_t at = lo;
        if (dm)
            for (const auto& e : dm->edits(li)) {
                const std::size_t eb = byte_of_col(s, e.beg), ee = byte_of_col(s, e.end);
                if (eb < lo) continue;
                if (eb >= hi && hi < s.size()) break;
                text_runs(at, eb);
                if (e.own) {   // the buffer's own character, in the cells it covers
                    flush();
                    const std::size_t had = runs.size();
                    tab_cells = static_cast<std::size_t>(e.width);
                    text_runs(eb, ee);
                    flush();
                    if (s[eb] != '\t' && runs.size() == had + 1) {
                        Node glyph = std::move(runs.back());
                        runs.back() = (h(node(std::move(glyph))) | size(static_cast<float>(e.width) * l.cell_w, l.line_h) | center).build();
                    }
                } else if (e.image) {   // the picture is its own layer (TextArea::view): keep its columns
                    flush();
                    if (e.width > 0) runs.push_back((box() | size(static_cast<float>(e.width) * l.cell_w, l.line_h)).build());
                } else
                    shown_text(e);
                at = std::max(at, ee);
            }
        text_runs(at, hi);
        flush();
    };
    // Indian scripts: a word is shaped as one, by a font whose letters are not a cell wide. It gets the cells it is
    // counted in, so what comes after it, a click there and the cursor agree.
    const auto indic = [&](std::size_t i) {
        return i + 2 < s.size() && s[i] == '\xE0' && static_cast<unsigned char>(s[i + 1]) >= 0xA4 && static_cast<unsigned char>(s[i + 1]) <= 0xB5;
    };
    const auto emit_words = [&](std::size_t lo, std::size_t hi) {
        std::size_t w = lo;
        while (dm && w < hi && !indic(w)) ++w;
        if (!dm || w >= hi) { emit(lo, hi); return; }   // (nearly every line)
        const auto edits = dm->edits(li);
        // the cell column `col` is shown at; asked from left to right
        std::size_t next = 0;
        int shift = 0;
        const auto cell = [&](int col) {
            for (; next < edits.size() && edits[next].end <= col && (edits[next].beg < col || edits[next].beg == edits[next].end); ++next)
                shift += edits[next].width - (edits[next].end - edits[next].beg);
            return col + shift;
        };
        std::size_t at = lo, counted = 0;
        int col = 0;
        const auto col_at = [&](std::size_t byte) {
            for (; counted < byte; ++counted) col += (static_cast<unsigned char>(s[counted]) & 0xC0) != 0x80;
            return col;
        };
        while (w < hi) {
            std::size_t e = w;
            while (e < hi && indic(e)) e += 3;
            e = std::min(e, hi);
            emit(at, w);
            const int from_cell = cell(col_at(w)), cells = cell(col_at(e)) - from_cell;
            std::vector<Node> before = std::move(runs);
            runs.clear();
            emit(w, e);
            Node word = (h_list(std::move(runs)) | size(static_cast<float>(std::max(1, cells)) * l.cell_w, l.line_h) | align(mayag::Align::center) |
                         justify(mayag::Justify::center)).build();
            runs = std::move(before);
            runs.push_back(std::move(word));
            at = w = e;
            while (w < hi && !indic(w)) ++w;
        }
        emit(at, hi);
    };
    // Right-to-left text (DisplayMap::levels): the line is cut where its level
    // changes, the pieces put in the order they are read on screen (UAX #9's
    // L2), and within a right-to-left piece its words, and a word's runs. Each
    // run's letters the shaper turns round itself. So a letter stands in the
    // cell the cursor and a click take it to be in, however the piece is
    // coloured.
    if (const auto lv = dm ? dm->levels(li) : std::vector<std::uint8_t>{}; !lv.empty()) {
        struct Piece { std::size_t lo, hi; std::uint8_t level; int col_lo, col_hi; };
        std::vector<Piece> pieces;
        std::size_t b = 0;
        int col = 0;
        const auto step = [&] { ++b; while (b < s.size() && (static_cast<unsigned char>(s[b]) & 0xC0) == 0x80) ++b; ++col; };
        while (b < from && b < s.size()) step();
        while (b < upto && col < static_cast<int>(lv.size())) {
            const std::size_t lo = b;
            const int col_lo = col;
            const std::uint8_t level = lv[static_cast<std::size_t>(col)];
            while (b < upto && col < static_cast<int>(lv.size()) && lv[static_cast<std::size_t>(col)] == level) step();
            pieces.push_back({lo, std::min(b, upto), level, col_lo, col});
        }
        if (pieces.empty()) pieces.push_back({from, upto, 0, 0, 0});
        pieces.back().hi = upto;
        std::vector<std::uint8_t> levels;
        for (const auto& p : pieces) levels.push_back(p.level);
        std::vector<std::vector<Node>> drawn(pieces.size());
        for (std::size_t k = 0; k < pieces.size(); ++k) {
            runs.clear();
            if ((pieces[k].level & 1) == 0) {
                emit_words(pieces[k].lo, pieces[k].hi);
                drawn[k] = std::move(runs);
                continue;
            }
            // Word by word, each in the cells its letters are counted in: these
            // scripts' letters are not a cell wide (Arabic's join, and the font
            // that has them is not the code's), so a piece drawn as one came out
            // short of its cells, and a cursor far into it stood off its letter.
            rtl = true;
            std::vector<Node> words;
            std::size_t w = pieces[k].lo;
            for (int wc = pieces[k].col_lo; w < pieces[k].hi;) {
                const bool space = s[w] == ' ';
                std::size_t e = w;
                int ec = wc;
                while (e < pieces[k].hi && (s[e] == ' ') == space) {
                    ++e;
                    while (e < s.size() && (static_cast<unsigned char>(s[e]) & 0xC0) == 0x80) ++e;
                    ++ec;
                }
                runs.clear();
                emit(w, e);
                std::ranges::reverse(runs);
                const int cells = dm->display_col(li, ec) - dm->display_col(li, wc);
                if (cells > 0 && !runs.empty())
                    words.push_back((h_list(std::move(runs)) | size(static_cast<float>(cells) * l.cell_w, l.line_h) |
                                     align(mayag::Align::center) | justify(mayag::Justify::center)).build());
                else
                    for (auto& n : runs) words.push_back(std::move(n));
                w = e;
                wc = ec;
            }
            rtl = false;
            std::ranges::reverse(words);
            drawn[k] = std::move(words);
        }
        runs.clear();
        for (const std::uint32_t k : mayag::typo::bidi::visual_order(levels))
            for (auto& n : drawn[k]) runs.push_back(std::move(n));
        return (h_list(std::move(runs)) | align(mayag::Align::center)).build();
    }
    emit_words(from, upto);
    return (h_list(std::move(runs)) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
