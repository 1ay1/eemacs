// Document › flow: styled text wrapped between words, by the cells it takes.

#include <eemacs/tui/widgets/frame/window_tree/window/document/layout.hpp>

#include <algorithm>

#include <maya/element/text.hpp>

namespace eemacs::tui::document {

namespace {

/// One code point as it is drawn.
struct Glyph {
    std::string_view bytes;
    char32_t         cp = 0;
    int              seg = 0, w = 0;
};

[[nodiscard]] char32_t decode(std::string_view s) noexcept {
    const auto b = [&](std::size_t i) { return static_cast<char32_t>(static_cast<unsigned char>(s[i]) & 0x3F); };
    const auto c = static_cast<unsigned char>(s[0]);
    if (s.size() == 2) return (c & 0x1Fu) << 6 | b(1);
    if (s.size() == 3) return (c & 0x0Fu) << 12 | b(1) << 6 | b(2);
    if (s.size() == 4) return (c & 0x07u) << 18 | b(1) << 12 | b(2) << 6 | b(3);
    return c;
}

template <class F> void each_glyph(const std::vector<Seg>& in, F f) {
    for (std::size_t k = 0; k < in.size(); ++k) {
        const std::string_view s = in[k].text;
        if (in[k].pic >= 0) {   // (a picture is one letter, however wide)
            f(Glyph{.bytes = s, .cp = 0xFFFC, .seg = static_cast<int>(k), .w = static_cast<int>(s.size())});
            continue;
        }
        for (std::size_t i = 0; i < s.size();) {
            std::size_t n = 1;
            while (i + n < s.size() && n < 4 && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) ++n;
            Glyph g{.bytes = s.substr(i, n), .cp = decode(s.substr(i, n)), .seg = static_cast<int>(k)};
            i += n;
            if (g.cp == U'\t') g.bytes = " ", g.cp = U' ';
            if (g.cp != U'\n' && (g.cp < 0x20 || (g.cp >= 0x7F && g.cp < 0xA0))) continue;   // (a control byte is not for a terminal)
            if (g.cp == 0xA0) g.bytes = " ";
            g.w = g.cp == U'\n' ? 0 : g.cp < 0x7F ? 1 : maya::string_width(g.bytes);
            f(g);
        }
    }
}

/// What doesn't start a line, and what doesn't end one, where words have no spaces between them.
[[nodiscard]] bool closes(char32_t c) noexcept { return std::u32string_view(U"、。，．：；！？）」』】〉》〕ー…,.;:!?)]}").contains(c); }
[[nodiscard]] bool opens(char32_t c) noexcept { return std::u32string_view(U"（「『【〈《〔([{").contains(c); }

} // namespace

int width_of(const std::vector<Seg>& segs) noexcept {
    int w = 0;
    for (const auto& s : segs) w += maya::string_width(s.text);
    return w;
}

std::pair<int, int> measure(const std::vector<Seg>& in) {
    int widest = 0, longest = 0, line = 0, word = 0;
    each_glyph(in, [&](const Glyph& g) {
        if (g.cp == U'\n') { line = word = 0; return; }
        line += g.w;
        word = g.cp == U' ' ? 0 : g.w > 1 ? g.w : word + g.w;
        widest = std::max(widest, line);
        longest = std::max(longest, word);
    });
    return {widest, longest};
}

std::vector<std::vector<Seg>> flow(const std::vector<Seg>& in, int width, char side) {
    width = std::max(1, width);
    std::vector<std::vector<Seg>> out;
    std::vector<Glyph> line, gap, word;
    int line_w = 0, gap_w = 0, word_w = 0;
    const auto end_line = [&] {
        const int left = side == 'c' ? (width - line_w) / 2 : side == 'r' ? width - line_w : 0;
        int high = 1;
        for (const auto& g : line) high = std::max(high, in[static_cast<std::size_t>(g.seg)].rows);
        for (int r = 0; r < high; ++r) {
            std::vector<Seg> row;
            if (left > 0 && !line.empty()) row.push_back({std::string(static_cast<std::size_t>(left), ' ')});
            int seg = -1;
            for (const auto& g : line) {
                const Seg& from = in[static_cast<std::size_t>(g.seg)];
                const int slice = r - (high - from.rows);
                if (slice < 0) {   // over it: nothing
                    if (seg != -2) row.push_back({});
                    seg = -2;
                    row.back().text.append(static_cast<std::size_t>(g.w), ' ');
                    continue;
                }
                if (g.seg != seg) row.push_back({{}, from.style, from.act, from.pic, slice});
                seg = g.seg;
                row.back().text += g.bytes;
            }
            out.push_back(std::move(row));
        }
        line.clear();
        gap.clear();
        line_w = gap_w = 0;
    };
    const auto end_word = [&] {
        if (word.empty()) return;
        if (!line.empty() && line_w + gap_w + word_w > width) end_line();
        if (!line.empty()) line.insert(line.end(), gap.begin(), gap.end()), line_w += gap_w;
        gap.clear();
        gap_w = 0;
        for (const auto& g : word) {   // (a word wider than the line goes on under itself)
            if (line_w + g.w > width && !line.empty()) end_line();
            line.push_back(g);
            line_w += g.w;
        }
        word.clear();
        word_w = 0;
    };
    char32_t before = 0;
    int before_w = 0;
    bool ended = true;   // nothing since the last line's end
    each_glyph(in, [&](const Glyph& g) {
        ended = false;
        if (g.cp == U'\n') { end_word(); end_line(); before = 0; ended = true; return; }
        if (g.cp == U' ') {
            end_word();
            if (!line.empty()) gap.push_back(g), gap_w += g.w;
        } else {
            // Chinese and Japanese break between any two letters, but not before a stop
            const bool joined = g.w == 0 || before == 0x200D || closes(g.cp) || opens(before);
            if ((g.w > 1 || before_w > 1) && !joined) end_word();
            if (g.cp == 0xFFFC || before == 0xFFFC) end_word();   // (a one cell wide picture too)
            word.push_back(g);
            word_w += g.w;
        }
        if (g.w > 0 || g.cp == 0x200D) before = g.cp, before_w = std::max(g.w, g.cp == 0x200D ? 0 : g.w);
    });
    end_word();
    if (!line.empty() || (!ended && out.empty())) end_line();
    return out;
}

} // namespace eemacs::tui::document
