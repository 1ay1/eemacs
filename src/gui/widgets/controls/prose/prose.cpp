#include <cctype>
#include <eemacs/gui/widgets/controls/prose/prose.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include <eemacs/core/markdown.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

namespace md = eemacs::core::markdown;

float Prose::natural_width(const Ctx& c, const Look& l, std::string_view source, float most) {
    float w = 0;
    bool fenced = false;
    for (std::size_t a = 0; a <= source.size() && w < most;) {
        const std::size_t e = std::min(source.find('\n', a), source.size());
        std::string_view line = source.substr(a, e - a);
        a = e + 1;
        if (line.starts_with("```")) { fenced = !fenced; continue; }
        if (fenced) { w = std::max(w, l.advance(c, line, l.code - 1, true) + 22); continue; }
        while (!line.empty() && (line.front() == '#' || line.front() == ' ' || line.front() == '>')) line.remove_prefix(1);
        // (its marks, ` and *, are counted as letters: a little room to spare)
        w = std::max(w, l.advance(c, line, l.ui + 1, false) * 1.04f);
    }
    return std::min(w, most);
}

Node Prose::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float col_w = column;
    const float body = compact ? l.ui : l.ui + 1.5f;
    const float lead = compact ? 1.42f : 1.5f;
    int link_no = 0;
    // a paragraph: a node a word, so it wraps between them
    const auto words = [&](const std::vector<md::Span>& spans, float px, float width_, auto ink, bool heavy, mayag::Justify side = mayag::Justify::start) {
        std::vector<Node> out;
        for (const auto& s : spans) {
            const int link = s.link.empty() ? -1 : link_no++;
            const auto one = [&](std::string w) {
                if (s.code) {
                    // on the words' baseline: the box is behind the text, not around it
                    const float cw = l.advance(c, w, px * 0.9f, true) + 8;
                    out.push_back((z(box() | size(cw, px * 1.35f) | radius(corner(4)) | bg(face::fade(face::fg_default, 0.08f)) |
                                         absolute(0, px * (compact ? (lead - 1.35f) / 2 : 0.09f)),
                                     h(text_owned(std::move(w)) | font(px * 0.9f) | line_height(lead / 0.9f) | monospace | no_ligatures |
                                       fg(face::fg_default)) | pad(0, 4)) | size(cw, px * lead))
                                      .build());
                    return;
                }
                auto t = text_owned(std::move(w)) | font(px) | line_height(lead);
                if (link >= 0) t = std::move(t) | fg(face::fg_accent) | underline; else t = std::move(t) | fg(ink);
                if (heavy && compact) t = std::move(t) | semibold;
                else if (heavy || s.bold) t = std::move(t) | bold;
                if (s.italic) t = std::move(t) | italic;
                if (s.strike) t = std::move(t) | strikethrough;
                if (link >= 0 && links)
                    out.push_back((h(node(std::move(t).build())) | pointer_cursor | tooltip(s.link) |
                                   eemacs::gui::on(target::Act{Do::link, static_cast<std::uint16_t>(link)})).build());
                else out.push_back(std::move(t).build());
            };
            if (s.code && l.advance(c, s.text, px * 0.9f, true) + 8 <= width_) { one(s.text); continue; }
            // (a picture is not drawn here: what stands for it, marked, leads to it)
            std::string w = s.image ? "\u25a3 " : "";
            for (const char ch : s.text) {
                if (ch == '\n') {
                    if (!w.empty()) one(std::exchange(w, {}));
                    out.push_back((box() | size(width_, 0)).build());
                    continue;
                }
                w += ch;
                if (ch == ' ') one(std::exchange(w, {}));
            }
            if (!w.empty()) one(std::move(w));
        }
        return (h_list(std::move(out)) | wrap | width(width_) | justify(side)).build();   // every word is a line high: tops align as baselines do
    };
    const auto code = [&](const md::Block& b, float bw) {
        const float px = compact ? l.code - 1 : l.code * 0.95f;
        const float row_h = compact ? std::round(px * 1.45f) : l.line_h;
        // what follows ``` is a language's name as often as a file's ending: "python", "c++", "javascript"
        const auto t = Text::of(eemacs::core::Document::from(b.text, eemacs::core::lang_named(b.lang.substr(0, b.lang.find(' ')))));
        std::vector<Node> rows;
        // in a card a long line goes on under itself, indented (the whole of a
        // signature is what was asked for); on a page it runs to the edge
        const float cell = l.advance(c, "0", px, true);
        const int most = compact && cell > 0 ? static_cast<int>((bw - 20) / cell) : 0;
        for (int i = 0; i < t->line_count(); ++i) {
            const std::string_view s = t->line(i);
            if (i + 1 == t->line_count() && s.empty()) break;   // the text's last newline is not a row
            std::vector<std::size_t> cuts{0};
            if (most > 12) {
                int cols = 0, room = most;
                std::size_t from = 0, brk = std::string_view::npos;   // brk: after the last space or comma of this row
                for (std::size_t k = 0; k < s.size(); ++k) {
                    if ((static_cast<unsigned char>(s[k]) & 0xC0) == 0x80) continue;
                    if (cols == room) {
                        const std::size_t cut = brk != std::string_view::npos && brk > from ? brk : k;
                        cuts.push_back(cut);
                        cols = 0;
                        for (std::size_t j = cut; j < k; ++j) cols += (static_cast<unsigned char>(s[j]) & 0xC0) != 0x80;
                        from = cut;
                        brk = std::string_view::npos;
                        room = most - 4;
                    }
                    ++cols;
                    if (s[k] == ' ' || s[k] == ',') brk = k + 1;
                }
            }
            cuts.push_back(s.size());
            const auto spans = t->syntax(i);
            for (std::size_t part = 0; part + 1 < cuts.size(); ++part) {
                const std::size_t lo = cuts[part], hi = cuts[part + 1];
                std::vector<Node> runs;
                if (part > 0) runs.push_back((box() | size(4 * cell, 1)).build());
                std::size_t at = lo;
                const auto run = [&](std::size_t a, std::size_t e, auto tok, bool slanted) {
                    if (e <= a) return;
                    auto r = text_owned(std::string(s.substr(a, e - a))) | font(px) | monospace | no_ligatures | clip_text | fg(tok);
                    runs.push_back(slanted ? (std::move(r) | italic).build() : std::move(r).build());
                };
                for (const auto& sp : spans) {
                    const std::size_t a = std::max<std::size_t>(sp.beg, at), e = std::min<std::size_t>(sp.end, hi);
                    if (e <= a) continue;
                    run(at, a, face::fg_default, false);
                    run(a, e, token_of(sp.syntax), sp.syntax == Syn::comment);
                    at = e;
                }
                run(at, hi, face::fg_default, false);
                rows.push_back((h_list(std::move(runs)) | height(row_h) | align(mayag::Align::center)).build());
            }
        }
        auto block = h(v_list(std::move(rows))) | width(bw) | clip | bg(face::fade(face::fg_default, 0.05f));
        return compact ? (std::move(block) | pad(6, 10) | radius(corner(6))).build()
                       : (std::move(block) | pad(10, 14) | radius(corner(8)) | border(1, face::line_border)).build();
    };

    std::vector<Node> col;
    const auto doc = md::parse(source);
    for (std::size_t i = 0; i < doc.size(); ++i) {
        const auto& b = doc[i];
        using K = md::Block::Kind;
        const bool list = b.kind == K::item && i > 0 && doc[i - 1].kind == K::item;
        Node n = box().build();
        float above = i == 0 ? 0.0f : list ? (compact ? 2.0f : 4.0f) : compact ? 8.0f : 14.0f;
        // what is under a list's item starts where the item's text does; what is in a quote, beside its bars
        const auto item_in = [&](int level) { return (compact ? 2.0f : 8.0f) + (compact ? 16.0f : 22.0f) * static_cast<float>(level); };
        const float item_mark = compact ? 18.0f : 24.0f;
        const float quote_w = compact ? 13.0f : 17.0f;
        const float under = b.indent > 0 && b.kind != K::item ? item_in(b.indent - 1) + item_mark : 0.0f;
        const float bw = std::max(120.0f, col_w - quote_w * static_cast<float>(b.quote) - under);
        switch (b.kind) {
            case K::heading: {
                static constexpr float kSize[] = {26, 21, 17.5f, 15.5f, 14, 13};
                static constexpr float kCard[] = {2.5f, 2, 1, 0.5f, 0, 0};
                const int lv = std::clamp(b.level, 1, 6) - 1;
                const float size_ = compact ? l.ui + kCard[lv] : kSize[lv] + (l.ui - 13);
                if (i > 0) above = compact ? 10.0f : b.level <= 2 ? 26.0f : 20.0f;
                n = words(b.spans, size_, bw, face::fg_default, true);
                if (b.level <= 2 && !compact) n = (v(node(std::move(n)), box() | size(bw, 1) | bg(face::line_border)) | gap(6)).build();
                break;
            }
            case K::paragraph: n = words(b.spans, body, bw, compact ? face::fg_dim : face::fg_default, false); break;
            case K::item: {
                const float in = item_in(b.level);
                const float mark = item_mark;
                n = (h(box() | size(in, 1), h(text_owned(b.marker) | font(body) | line_height(lead) | fg(face::fg_dim)) | size(mark, body * lead),
                       node(words(b.spans, body, bw - in - mark, compact ? face::fg_dim : face::fg_default, false)))
                     | align(mayag::Align::start)).build();
                break;
            }
            case K::quote:
                n = words(b.spans, body, bw, b.alert.empty() ? face::fg_dim : face::fg_default, false);
                break;
            case K::code: n = code(b, bw); break;
            case K::rule: n = (box() | size(bw, 1) | bg(face::line_border)).build(); break;
            case K::table: {
                std::size_t cols = 1;
                for (const auto& r : b.rows) cols = std::max(cols, r.size());
                // columns as wide as what is in them asks for, within the page
                std::vector<float> w(cols, 0);
                for (const auto& r : b.rows)
                    for (std::size_t k = 0; k < r.size(); ++k) {
                        float x = 26;
                        for (const auto& s : r[k]) x += l.advance(c, s.text, body, s.code) * 1.06f + (s.code ? 10.0f : 0.0f);
                        w[k] = std::max(w[k], x);
                    }
                float total = 0;
                for (const float x : w) total += x;
                if (total > bw)
                    for (float& x : w) x = std::max(48.0f, x * bw / total);
                std::vector<Node> rows;
                for (std::size_t r = 0; r < b.rows.size(); ++r) {
                    std::vector<Node> line;
                    for (std::size_t k = 0; k < cols; ++k)
                        line.push_back((h(node(words(k < b.rows[r].size() ? b.rows[r][k] : std::vector<md::Span>{}, body, w[k] - 24,
                                                     face::fg_default, r == 0,
                                                     k < b.align.size() && b.align[k] == 'c' ? mayag::Justify::center
                                                     : k < b.align.size() && b.align[k] == 'r' ? mayag::Justify::end : mayag::Justify::start)))
                                        | pad(compact ? 4 : 6, 12) | width(w[k])).build());
                    auto row = h_list(std::move(line));
                    rows.push_back(r == 0 ? (std::move(row) | bg(face::fade(face::fg_default, 0.05f))).build() : std::move(row).build());
                    if (r + 1 < b.rows.size()) rows.push_back((box() | height(1) | width(std::min(total, bw)) | bg(face::line_border)).build());
                }
                n = (v_list(std::move(rows)) | border(1, face::line_border) | radius(corner(6)) | clip).build();
                break;
            }
        }
        if (under > 0) n = (h(box() | size(under, 1), node(std::move(n))) | align(mayag::Align::start)).build();
        if (b.quote > 0) {
            // a quote's bars run down beside everything in it, the room between its blocks too;
            // an alert (> [!NOTE]) has its colour and says what it is over its first block
            const bool goes_on = i > 0 && doc[i - 1].quote > 0;
            const bool named = !b.alert.empty() && !(goes_on && doc[i - 1].alert == b.alert);
            const auto tone = b.alert == "tip" ? face::git_added : b.alert == "important" ? face::fl_keyword : b.alert == "warning" ? face::git_modified
                              : b.alert == "caution" ? face::git_removed : face::fg_accent;
            std::vector<Node> inside;
            if (goes_on && above > 0) inside.push_back((box() | size(1, above)).build());
            if (named) {
                std::string title = b.alert;
                title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
                inside.push_back((text_owned(std::move(title)) | font(body) | line_height(lead) | semibold | fg(tone)).build());
            }
            inside.push_back(std::move(n));
            std::vector<Node> row;
            for (int q = 0; q < b.quote; ++q) {
                row.push_back((box() | width(3) | radius(1.5f) | bg(b.alert.empty() ? face::fade(face::fg_accent, 0.5f) : face::fade(tone, 0.85f))).build());
                row.push_back((box() | size(quote_w - 3, 1)).build());
            }
            row.push_back((v_list(std::move(inside)) | align(mayag::Align::start)).build());
            n = (h_list(std::move(row)) | align(mayag::Align::stretch)).build();
            if (goes_on) above = 0;
        }
        if (above > 0) col.push_back((box() | size(1, above)).build());
        col.push_back(std::move(n));
    }
    return (v_list(std::move(col)) | align(mayag::Align::start)).build();
}

} // namespace eemacs::gui
