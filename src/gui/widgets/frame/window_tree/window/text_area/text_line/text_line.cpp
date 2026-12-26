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
} // namespace

Node TextLine::view(const Ctx&) const {
    using namespace mayag::dsl;
    using Token = mayag::var::Token;
    const Text& t = *text;
    const int li = line;
    const Look& l = look;
    const eemacs::core::DisplayMap* dm = display;
    std::size_t to = this->to;
    const std::string_view s = t.line(li);
    to = std::min(to, s.size());   // the bytes to draw: of a long line, what is on screen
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
            std::string seg;
            for (char ch : s.substr(x, y - x)) seg += ch == '\t' ? std::string(tab_cells, ' ') : shown(ch);
            auto run = text_owned(std::move(seg)) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text;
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
        std::string seg;
        for (char ch : s.substr(a, b - a)) seg += ch == '\t' ? std::string(tab_cells, ' ') : shown(ch);
        auto run = text_owned(std::move(seg)) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text | fg(tok);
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
            runs.push_back((h(h(text_owned(std::string("\u22ef")) | font(l.code) | fg(face::fg_dim)) | size(3 * l.cell_w - 4, l.line_h - 6) | center |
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
            run = fs.has_fg ? std::move(run) | fg(rgb(fs.fg)) : std::move(run) | fg(face::fg_faint);
            if (fs.bold) run = std::move(run) | bold;
            if (fs.italic) run = std::move(run) | italic;
            if (fs.underline) run = std::move(run) | underline;
            if (fs.has_bg) on_bg(std::move(run).build(), fs.bg);
            else plain(std::move(run).build());
        } else {
            plain((text_owned(std::move(seg)) | font(l.code) | monospace | ligatures(l.ligatures) | clip_text | fg(face::fg_faint)).build());
        }
    };
    std::size_t at = from;
    if (dm)
        for (const auto& e : dm->edits(li)) {
            const std::size_t eb = byte_of_col(s, e.beg), ee = byte_of_col(s, e.end);
            if (eb < from) continue;
            if (eb >= to && to < s.size()) break;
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
                runs.push_back((box() | size(static_cast<float>(e.width) * l.cell_w, l.line_h)).build());
            } else
                shown_text(e);
            at = std::max(at, ee);
        }
    text_runs(at, to);
    flush();
    return (h_list(std::move(runs)) | align(mayag::Align::center)).build();
}

} // namespace eemacs::gui
