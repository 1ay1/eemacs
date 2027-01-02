// eemacs::core — DisplayMap: invisible text, display strings, before/after
// strings, as a window shows them.

#include <eemacs/core/display.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include <eemacs/core/edit.hpp>
#include <mayag/font/bidi.hpp>

namespace eemacs::core {

namespace {
[[nodiscard]] std::uint64_t mix(std::uint64_t h, std::uint64_t v) noexcept {
    return (h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2))) * 0x100000001b3ULL;
}

/// Does `c` cover two cells (East Asian Wide / Fullwidth, emoji)?
[[nodiscard]] bool two_cells(char32_t c) noexcept {
    static constexpr std::pair<char32_t, char32_t> kWide[] = {
        {0x1100, 0x115F},   {0x2E80, 0x303E},   {0x3041, 0x33FF},   {0x3400, 0x4DBF},   {0x4E00, 0xA4CF},
        {0xA960, 0xA97F},   {0xAC00, 0xD7A3},   {0xF900, 0xFAFF},   {0xFE30, 0xFE6F},   {0xFF00, 0xFF60},
        {0xFFE0, 0xFFE6},   {0x1F300, 0x1F64F}, {0x1F680, 0x1F6FF}, {0x1F900, 0x1F9FF}, {0x20000, 0x3FFFD},
    };
    const auto it = std::ranges::upper_bound(kWide, c, {}, &std::pair<char32_t, char32_t>::first);
    if (it != std::begin(kWide) && c <= std::prev(it)->second) return true;
    // what is drawn as a picture though it sits among the symbols (Emoji_Presentation), and the newer emoji
    static constexpr std::pair<char32_t, char32_t> kEmoji[] = {
        {0x231A, 0x231B}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE}, {0x2614, 0x2615}, {0x2648, 0x2653},
        {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1}, {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE},
        {0x26D4, 0x26D4}, {0x26EA, 0x26EA}, {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD}, {0x2705, 0x2705},
        {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E}, {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797},
        {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55}, {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF},
        {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F1E6, 0x1F1FF}, {0x1F200, 0x1F2FF}, {0x1F7E0, 0x1F7EB}, {0x1FA70, 0x1FAFF},
    };
    const auto e = std::ranges::upper_bound(kEmoji, c, {}, &std::pair<char32_t, char32_t>::first);
    return e != std::begin(kEmoji) && c <= std::prev(e)->second;
}

/// Is `c` drawn on the character before it, taking no cell of its own: an
/// accent, a vowel sign, a variation selector, a skin tone, a joiner?
[[nodiscard]] bool joins_before(char32_t c) noexcept {
    if (c < 0x300) return false;
    static constexpr std::pair<char32_t, char32_t> kMarks[] = {
        {0x0300, 0x036F}, {0x0483, 0x0489}, {0x0591, 0x05BD}, {0x05BF, 0x05BF}, {0x05C1, 0x05C2}, {0x05C4, 0x05C5}, {0x05C7, 0x05C7},
        {0x0610, 0x061A}, {0x064B, 0x065F}, {0x0670, 0x0670}, {0x06D6, 0x06DC}, {0x06DF, 0x06E4}, {0x06E7, 0x06E8}, {0x06EA, 0x06ED},
        {0x0711, 0x0711}, {0x0730, 0x074A}, {0x07A6, 0x07B0}, {0x0816, 0x082D}, {0x08D3, 0x08E1}, {0x08E3, 0x0902}, {0x093A, 0x093A},
        {0x093C, 0x093C}, {0x0941, 0x0948}, {0x094D, 0x094D}, {0x0951, 0x0957}, {0x0962, 0x0963}, {0x0981, 0x0981}, {0x09BC, 0x09BC},
        {0x09C1, 0x09C4}, {0x09CD, 0x09CD}, {0x0A01, 0x0A02}, {0x0A3C, 0x0A3C}, {0x0A41, 0x0A4D}, {0x0ABC, 0x0ABC}, {0x0AC1, 0x0ACD},
        {0x0B3C, 0x0B3C}, {0x0B41, 0x0B4D}, {0x0BCD, 0x0BCD}, {0x0C3E, 0x0C40}, {0x0C46, 0x0C56}, {0x0CBC, 0x0CBC}, {0x0CCC, 0x0CCD},
        {0x0D41, 0x0D44}, {0x0D4D, 0x0D4D}, {0x0E31, 0x0E31}, {0x0E34, 0x0E3A}, {0x0E47, 0x0E4E}, {0x0EB1, 0x0EB1}, {0x0EB4, 0x0EBC},
        {0x0EC8, 0x0ECD}, {0x0F18, 0x0F19}, {0x0F71, 0x0F7E}, {0x0F80, 0x0F84}, {0x1AB0, 0x1AFF}, {0x1DC0, 0x1DFF}, {0x200B, 0x200F},
        {0x202A, 0x202E}, {0x2060, 0x2064}, {0x20D0, 0x20F0}, {0x3099, 0x309A}, {0xFE00, 0xFE0F}, {0xFE20, 0xFE2F}, {0xFEFF, 0xFEFF},
        {0x1F3FB, 0x1F3FF}, {0xE0020, 0xE007F}, {0xE0100, 0xE01EF},
    };
    const auto it = std::ranges::upper_bound(kMarks, c, {}, &std::pair<char32_t, char32_t>::first);
    return it != std::begin(kMarks) && c <= std::prev(it)->second;
}

/// Is `c` a letter of one cell that a code font hardly ever has? Drawn from another
/// font, at that font's width, it moved all after it off the cells they are counted in:
/// each is put in a cell of its own. (Thai and Lao letters don't join.)
[[nodiscard]] bool from_elsewhere(char32_t c) noexcept {
    return (c >= 0x0E00 && c <= 0x0EFF) || (c >= 0xFF61 && c <= 0xFFDC) || (c >= 0xFFE8 && c <= 0xFFEE) || (c >= 0xE000 && c <= 0xF8FF) ||
           (c >= 0x1D400 && c <= 0x1D7FF) || (c >= 0x2600 && c <= 0x27BF) || (c >= 0x2B00 && c <= 0x2BFF) || (c >= 0x1F000 && c <= 0x1FAFF) || c >= 0xF0000;   // (\u263A may come from the font of the emoji, twice as wide)
}

/// The Indic scripts whose blocks are laid out alike (Devanagari to Malayalam): where in its block `c` stands.
[[nodiscard]] constexpr bool indic(char32_t c) noexcept { return c >= 0x0900 && c <= 0x0D7F; }
/// Does `c` join the consonant after it to the one before: a virama, where the script writes conjuncts
/// (not Tamil, whose pulli is a dot over the letter and no more)?
[[nodiscard]] constexpr bool conjoins(char32_t c) noexcept { return indic(c) && (c & 0x7F) == 0x4D && (c & ~0x7Fu) != 0x0B80; }
[[nodiscard]] constexpr bool indic_consonant(char32_t c) noexcept {
    const char32_t at = c & 0x7F;
    return indic(c) && ((at >= 0x15 && at <= 0x39) || (at >= 0x58 && at <= 0x5F) || (at >= 0x78 && c < 0x0980));
}
/// A vowel sign (or a visarga, an anusvara) that has a cell of its own.
[[nodiscard]] constexpr bool indic_sign(char32_t c) noexcept {
    const char32_t at = c & 0x7F;
    return indic(c) && ((at >= 0x3E && at <= 0x4C) || at == 0x02 || at == 0x03);
}
/// Does consonant `c`, joined to `before` by a virama, take a cell more? Not where the two are written
/// as one letter in the scripts of the north (Devanagari, Bengali, Gujarati, Oriya): a ra after a
/// consonant is a stroke on it (प्र, त्र), a ra before one a hook over it (र्क), and क्ष and ज्ञ are letters.
[[nodiscard]] constexpr bool conjunct_cell(char32_t before, char32_t c) noexcept {
    if (c >= 0x0B80) return true;
    const char32_t a = before & 0x7F, b = c & 0x7F;
    return !(b == 0x30 || a == 0x30 || (a == 0x15 && b == 0x37) || (a == 0x1C && b == 0x1E));
}

/// The character at byte `i` of `s` and how many bytes it is (a broken one: itself, one byte).
[[nodiscard]] std::pair<char32_t, std::size_t> decode_at(std::string_view s, std::size_t i) noexcept {
    const auto b = static_cast<unsigned char>(s[i]);
    const std::size_t len = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
    if (len == 1 || i + len > s.size()) return {b, 1};
    char32_t c = len == 2 ? b & 0x1Fu : len == 3 ? b & 0x0Fu : b & 0x07u;
    for (std::size_t k = 1; k < len; ++k) c = c << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
    return {c, len};
}
} // namespace

int text_cells(std::string_view s) noexcept {
    int n = 0;
    for (std::size_t i = 0; i < s.size();) {
        if (static_cast<unsigned char>(s[i]) < 0x80) { ++n, ++i; continue; }
        const auto [c, len] = decode_at(s, i);
        if (!joins_before(c)) n += two_cells(c) ? 2 : 1;
        i += len;
    }
    return n;
}

std::pair<float, float> image_display_size(const ImageSpec& s, float w, float h) noexcept {
    if (w <= 0 || h <= 0) return {0, 0};
    // :width / :height: one given scales the other with it
    if (s.width > 0 && s.height > 0) w = static_cast<float>(s.width), h = static_cast<float>(s.height);
    else if (s.width > 0) h = h * static_cast<float>(s.width) / w, w = static_cast<float>(s.width);
    else if (s.height > 0) w = w * static_cast<float>(s.height) / h, h = static_cast<float>(s.height);
    // :max-width / :max-height shrink it, keeping the aspect
    if (s.max_width > 0 && w > static_cast<float>(s.max_width)) h = h * static_cast<float>(s.max_width) / w, w = static_cast<float>(s.max_width);
    if (s.max_height > 0 && h > static_cast<float>(s.max_height)) w = w * static_cast<float>(s.max_height) / h, h = static_cast<float>(s.max_height);
    const float k = s.scale > 0 ? s.scale : 1.0f;
    return {std::max(1.0f, std::round(w * k)), std::max(1.0f, std::round(h * k))};
}

std::shared_ptr<const DisplayMap> DisplayMap::build(std::span<const DisplayEdit> edits, const Document& doc,
                                                    int tab_width) {
    auto m = std::make_shared<DisplayMap>();
    m->doc_ = doc;
    m->tab_ = std::clamp(tab_width, 1, 64);
    const int n = doc.line_count();
    std::vector<std::pair<int, LineEdit>> flat;
    for (const auto& e : edits) {
        if (e.beg.line < 0 || e.beg.line >= n || e.end.line < e.beg.line || e.end.line >= n) continue;
        if (e.end.line == e.beg.line && e.end.col < e.beg.col) continue;
        const int la = e.beg.line, lb = e.end.line;
        // whole lines made invisible (magit sections, outline bodies): those
        // lines are simply not shown; the line after keeps its own text and faces
        if (lb > la && e.beg.col == 0 && e.end.col == 0 && e.text.empty() && !e.image) {
            m->hidden_.emplace_back(la, lb - 1);
            continue;
        }
        const int eol_a = code_points(doc.line(la));
        LineEdit le{.beg = std::clamp(e.beg.col, 0, eol_a), .text = e.text, .face = e.face, .image = e.image};
        if (lb == la) {
            le.end = std::clamp(e.end.col, le.beg, eol_a);
        } else {
            // a fold: the lines after `la` up to `lb` are gone, and the rest of
            // `lb` (after the fold's end) continues line `la`
            m->hidden_.emplace_back(la + 1, lb);
            le.end = eol_a;
            const std::string_view tail = doc.line(lb);
            const std::size_t cut = col_to_byte(tail, std::clamp(e.end.col, 0, code_points(tail)));
            le.text += tail.substr(cut);
        }
        le.width = le.image ? 1 : code_points(le.text);   // an image: one glyph until a frontend sizes it
        if (le.beg == le.end && le.text.empty() && !le.image) continue;
        flat.emplace_back(la, std::move(le));
    }
    // hidden ranges: sorted and merged
    std::ranges::sort(m->hidden_);
    std::vector<std::pair<int, int>> merged;
    for (const auto& r : m->hidden_) {
        if (!merged.empty() && r.first <= merged.back().second + 1) merged.back().second = std::max(merged.back().second, r.second);
        else merged.push_back(r);
    }
    m->hidden_ = std::move(merged);
    // per line, sorted by start (inserts before ranges at the same column);
    // edits starting inside an earlier replaced/hidden range are dropped
    std::ranges::stable_sort(flat, [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first < b.first;
        if (a.second.beg != b.second.beg) return a.second.beg < b.second.beg;
        return (a.second.end - a.second.beg) < (b.second.end - b.second.beg);
    });
    for (auto& [l, e] : flat) {
        if (m->hidden(l)) continue;   // inside a fold
        if (m->lines_.empty() || m->lines_.back().first != l) m->lines_.push_back({l, {}});
        auto& v = m->lines_.back().second;
        if (!v.empty() && e.beg < v.back().end) continue;
        v.push_back(std::move(e));
    }
    return m;
}

std::shared_ptr<const DisplayMap> DisplayMap::with_images(const std::function<ImageFit(int)>& fit, float cell_w,
                                                          float line_h) const {
    auto m = std::make_shared<DisplayMap>(*this);
    m->extra_.clear();
    const float cw = std::max(1.0f, cell_w), lh = std::max(1.0f, line_h);
    for (auto& [l, v] : m->lines_) {
        int extra = 0;
        for (auto& e : v) {
            if (!e.image) continue;
            const ImageFit f = fit(e.image);
            e.handle = f.handle;
            e.px_w = f.w;
            e.px_h = f.h;
            e.width = std::max(1, static_cast<int>(std::ceil(f.w / cw - 0.01f)));
            extra = std::max(extra, static_cast<int>(std::ceil(f.h / lh - 0.01f)) - 1);
        }
        if (extra > 0) m->extra_.emplace_back(l, extra);
    }
    return m;
}

std::shared_ptr<const DisplayMap> DisplayMap::with_cells() const {
    auto m = std::make_shared<DisplayMap>(*this);
    m->cells_ = true;
    return m;
}

std::shared_ptr<const DisplayMap> DisplayMap::with_wrap(int cols) const {
    auto m = std::make_shared<DisplayMap>(*this);
    m->wrap_ = std::max(8, cols);
    m->rows_.clear();
    return m;
}

std::shared_ptr<const DisplayMap> DisplayMap::typed(const Document& doc, int l, int col, int n) const {
    auto m = std::make_shared<DisplayMap>(*this);
    m->doc_ = doc;
    m->rows_.erase(l);
    m->bidi_.erase(l);
    const auto it = std::ranges::lower_bound(m->lines_, l, {}, &std::pair<int, std::vector<LineEdit>>::first);
    if (it == m->lines_.end() || it->first != l) return m;
    const int from = n < 0 ? col + n : col;   // what was taken out began here
    for (auto& e : it->second) {
        if (n > 0) {
            if (e.beg >= col) e.beg += n, e.end += n;   // (what is shown at the cursor stays after what is typed)
            else if (e.end > col) e.end += n;
        } else {
            const auto moved = [&](int c) { return c <= from ? c : std::max(from, c + n); };
            e.beg = moved(e.beg), e.end = moved(e.end);
        }
    }
    std::erase_if(it->second, [](const LineEdit& e) { return e.beg == e.end && e.text.empty() && !e.image; });
    if (it->second.empty()) m->lines_.erase(it);
    return m;
}

const DisplayMap::Rows& DisplayMap::rows(int l) const {
    static const Rows one;
    if (!wrap_ || l < 0 || l >= doc_.line_count()) return one;
    if (const auto it = rows_.find(l); it != rows_.end()) return it->second;
    Rows& out = rows_[l];
    const std::string_view s = doc_.line(l);
    if (s.size() > 20000 || hidden(l) || (s.size() <= static_cast<std::size_t>(wrap_) && plain(l))) return out;
    const auto ed = edits(l);
    if (std::ranges::any_of(ed, [](const LineEdit& e) { return e.image != 0; })) return out;
    // each column's display column, and the line's end
    const int n = code_points(s);
    std::vector<int> at(static_cast<std::size_t>(n) + 1);
    int d = 0, col = 0;
    std::size_t e = 0;
    while (col <= n) {
        if (e < ed.size() && ed[e].beg <= col) {
            if (ed[e].end > ed[e].beg)
                for (; col < std::min(ed[e].end, n + 1); ++col) at[static_cast<std::size_t>(col)] = d;
            d += ed[e++].width;
            continue;
        }
        at[static_cast<std::size_t>(col++)] = d++;
    }
    const auto dcol = [&](int c) { return at[static_cast<std::size_t>(c)]; };
    std::vector<bool> space(static_cast<std::size_t>(n) + 1, false);
    col = 0;
    for (const char c : s)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) space[static_cast<std::size_t>(col++)] = c == ' ' || c == '\t';
    int first = 0;
    while (first < n && space[static_cast<std::size_t>(first)]) ++first;
    out.indent = std::min(dcol(first), wrap_ / 2);
    int start = 0, room = wrap_, brk = -1;   // brk: the last column after a space on this row
    for (int c = first; c < n; ++c) {
        if (space[static_cast<std::size_t>(c)]) continue;   // spaces hang past the edge
        if (c > first && space[static_cast<std::size_t>(c - 1)]) brk = c;
        while (dcol(c + 1) - dcol(start) > room) {
            const int to = brk > start ? brk : c > start ? c : c + 1;
            if (to >= n || to <= start) break;
            start = to;
            room = wrap_ - out.indent;
            out.next.push_back({to, dcol(to)});
        }
    }
    return out;
}

namespace {
/// Might these bytes hold right-to-left text, or a mark that orders it? (A
/// little wide of it, never short: the levels decide.)
[[nodiscard]] bool rtl_bytes(std::string_view s) noexcept {
    const auto* p = reinterpret_cast<const unsigned char*>(s.data());
    const std::size_t n = s.size();
    for (std::size_t i = 0; i < n; ++i) {
        const unsigned char c = p[i];
        if (c < 0xD6) continue;
        if (c <= 0xDF) return true;   // U+0580..U+07FF: Hebrew, Arabic, Syriac, Thaana, N'Ko
        if (i + 2 >= n) break;
        const unsigned char d = p[i + 1], e = p[i + 2];
        if (c == 0xE0 && d >= 0xA0 && d <= 0xA3) return true;   // U+0800..U+08FF
        if (c == 0xE2 && ((d == 0x80 && ((e >= 0xAA && e <= 0xAE) || e == 0x8F)) || (d == 0x81 && e >= 0xA6 && e <= 0xA9))) return true;   // embeddings, isolates, RLM
        if (c == 0xEF && ((d >= 0xAC && d <= 0xB7) || (d >= 0xB9 && d <= 0xBB))) return true;   // presentation forms
        if (c == 0xF0 && (d == 0x90 || d == 0x9E) && e >= 0xA0) return true;   // U+10800.., U+1E800..
    }
    return false;
}
} // namespace

bool DisplayMap::rtl(int l) const {
    if (l < 0 || l >= doc_.line_count()) return false;
    const std::string_view s = doc_.line(l);
    return s.size() < 4096 && rtl_bytes(s) && bidi(l) != nullptr;
}

std::vector<std::uint8_t> DisplayMap::levels(int l) const {
    const Bidi* b = l >= 0 && l < doc_.line_count() && doc_.line(l).size() < 4096 && rtl_bytes(doc_.line(l)) ? bidi(l) : nullptr;
    return b ? b->level : std::vector<std::uint8_t>{};
}

const DisplayMap::Bidi* DisplayMap::bidi(int l) const {
    if (const auto it = bidi_.find(l); it != bidi_.end()) return it->second.level.empty() ? nullptr : &it->second;
    Bidi& b = bidi_[l];
    const std::string_view s = doc_.line(l);
    std::vector<char32_t> text;
    for (std::size_t i = 0; i < s.size();) {
        const auto [c, len] = decode_at(s, i);
        text.push_back(c);
        i += std::max<std::size_t>(1, len);
    }
    const int n = static_cast<int>(text.size());
    // a mark that is drawn as its number (eemacs-hidden.el) turns nothing around: the line reads as the program does
    for (const auto& e : edits(l))
        if (e.width > 0)
            for (int c = std::max(0, e.beg); c < std::min(e.end, n); ++c)
                if (auto& ch = text[static_cast<std::size_t>(c)]; (ch >= 0x202A && ch <= 0x202E) || (ch >= 0x2066 && ch <= 0x2069) || ch == 0x200E || ch == 0x200F)
                    ch = 0x200B;
    namespace bd = mayag::typo::bidi;
    const bd::Paragraph para = bd::resolve(text, bd::Direction::ltr);
    std::vector<std::uint8_t> lv = bd::line_levels(text, para, 0, text.size());
    if (std::ranges::all_of(lv, [](std::uint8_t v) { return v == 0; })) return nullptr;   // (b.level stays empty: asked once)
    // each column's display column, as display_col gives it, in one walk
    std::vector<int> dcol(static_cast<std::size_t>(n) + 1);
    {
        const auto es = edits(l);
        std::size_t ei = 0;
        int shift = 0;
        for (int c = 0; c <= n; ++c) {
            int d = -1;
            while (ei < es.size() && es[ei].beg <= c) {
                const auto& e = es[ei];
                if (e.beg == e.end) { shift += e.width; ++ei; continue; }
                if (c < e.end) { d = e.beg + shift; break; }
                shift += e.width - (e.end - e.beg);
                ++ei;
            }
            dcol[static_cast<std::size_t>(c)] = d >= 0 ? d : c + shift;
        }
    }
    b.row.assign(static_cast<std::size_t>(n), 0);
    b.x.assign(static_cast<std::size_t>(n), 0);
    b.w.assign(static_cast<std::size_t>(n), 0);
    for (int c = 0; c < n; ++c) b.w[static_cast<std::size_t>(c)] = std::max(0, dcol[static_cast<std::size_t>(c) + 1] - dcol[static_cast<std::size_t>(c)]);
    const Rows& r = rows(l);
    for (std::size_t k = 0; k <= r.next.size(); ++k) {   // L2, a row at a time
        const int from = k == 0 ? 0 : r.next[k - 1].col, to = k < r.next.size() ? r.next[k].col : n;
        int xv = k == 0 ? dcol[0] : r.indent;
        b.start.push_back(xv);
        if (to > from) {
            const auto ord = bd::visual_order(std::span<const std::uint8_t>(lv).subspan(static_cast<std::size_t>(from), static_cast<std::size_t>(to - from)));
            for (const std::uint32_t o : ord) {
                const auto c = static_cast<std::size_t>(from) + o;
                b.row[c] = static_cast<int>(k);
                b.x[c] = xv;
                xv += b.w[c];
            }
        }
        b.end.push_back(xv);
    }
    b.level = std::move(lv);
    return &b;
}

DisplayMap::Span DisplayMap::span_of(int l, int col) const {
    if (const Bidi* b = rtl(l) ? bidi(l) : nullptr; b && col >= 0 && col < static_cast<int>(b->x.size())) {
        const auto c = static_cast<std::size_t>(col);
        return {b->row[c], b->x[c], b->w[c]};
    }
    const Cell at = cell_of(l, col);
    return {at.row, at.x, display_col(l, col + 1) - display_col(l, col)};
}

DisplayMap::Cell DisplayMap::cell_of(int l, int col) const {
    if (const Bidi* b = rtl(l) ? bidi(l) : nullptr) {
        const int n = static_cast<int>(b->x.size());
        if (col >= n || col < 0) return Cell{static_cast<int>(b->end.size()) - 1, b->end.back()};
        const auto c = static_cast<std::size_t>(col);
        // Before a letter read left to right: its left edge. Before one read
        // right to left: the right edge of what comes before it when that reads
        // left to right (or the row's start), else its own right edge, where
        // reading it begins. So the two ends of a right-to-left stretch are two
        // places, not one: before its first letter, and after its last.
        if (!(b->level[c] & 1)) return Cell{b->row[c], b->x[c]};
        if (col == 0 || b->row[c - 1] != b->row[c]) return Cell{b->row[c], b->start[static_cast<std::size_t>(b->row[c])]};
        if (!(b->level[c - 1] & 1)) return Cell{b->row[c], b->x[c - 1] + b->w[c - 1]};
        return Cell{b->row[c], b->x[c] + b->w[c]};
    }
    const Rows& r = rows(l);
    const int d = display_col(l, col);
    int k = static_cast<int>(r.next.size());
    while (k > 0 && r.next[static_cast<std::size_t>(k - 1)].col > col) --k;
    return k == 0 ? Cell{0, d} : Cell{k, d - r.next[static_cast<std::size_t>(k - 1)].dcol + r.indent};
}

int DisplayMap::col_at(int l, int row, int x) const {
    if (const Bidi* b = rtl(l) ? bidi(l) : nullptr) {
        // the place between two cells (cell_of's rule, the other way)
        const int n = static_cast<int>(b->x.size());
        const int k = std::clamp(row, 0, static_cast<int>(b->end.size()) - 1);
        const bool last_row = k + 1 == static_cast<int>(b->end.size());
        int left = -1, right = -1, first = -1, last = -1;   // the columns whose cells end / begin at x; the row's first and last
        for (int c = 0; c < n; ++c) {
            const auto i = static_cast<std::size_t>(c);
            if (b->row[i] != k) continue;
            if (first < 0) first = c;
            last = c;
            if (b->w[i] == 0) continue;
            if (b->x[i] + b->w[i] == x || (b->x[i] < x && x < b->x[i] + b->w[i] && 2 * (x - b->x[i]) >= b->w[i])) left = c;
            else if (b->x[i] == x || (b->x[i] < x && x < b->x[i] + b->w[i])) right = c;
        }
        if (first < 0) return n;
        // the position whose caret stands exactly there
        for (int c = first; c <= last; ++c)
            if (const Cell at = cell_of(l, c); at.row == k && at.x == x) return c;
        if (last_row && b->end.back() == x) return n;
        const auto odd = [&](int c) { return (b->level[static_cast<std::size_t>(c)] & 1) != 0; };
        const auto after = [&](int c) { return last_row ? c + 1 : std::min(c + 1, last); };
        if (right >= 0 && !odd(right)) return right;
        if (left < 0 && right >= 0) return first;          // the row's start
        if (left >= 0 && !odd(left)) return after(left);
        if (left >= 0) return left;
        return x <= b->start[static_cast<std::size_t>(k)] ? first : last_row ? n : last;   // past the row's text
    }
    const Rows& r = rows(l);
    const int k = std::clamp(row, 0, static_cast<int>(r.next.size()));
    int from = 0;
    if (k > 0) {
        const RowStart& at = r.next[static_cast<std::size_t>(k - 1)];
        from = at.col;
        x = at.dcol + std::max(0, x - r.indent);
    }
    const int col = std::max(from, buffer_col(l, std::max(0, x)));
    return k < static_cast<int>(r.next.size()) ? std::min(col, r.next[static_cast<std::size_t>(k)].col - 1) : col;
}

int DisplayMap::extra_rows(int l) const {
    const auto it = std::ranges::lower_bound(extra_, l, {}, &std::pair<int, int>::first);
    return (it != extra_.end() && it->first == l ? it->second : 0) + (wrap_ ? static_cast<int>(rows(l).next.size()) : 0);
}

int DisplayMap::extra_in(int a, int b) const {
    int n = 0;
    for (auto it = std::ranges::lower_bound(extra_, a, {}, &std::pair<int, int>::first); it != extra_.end() && it->first < b; ++it)
        if (!hidden(it->first)) n += it->second;
    if (wrap_)
        for (int l = a; l < b; ++l)
            if (!hidden(l)) n += static_cast<int>(rows(l).next.size());
    return n;
}

bool DisplayMap::hidden(int l) const noexcept {
    const auto it = std::ranges::upper_bound(hidden_, l, {}, &std::pair<int, int>::first);
    return it != hidden_.begin() && std::prev(it)->second >= l;
}

int DisplayMap::next_shown(int l) const noexcept {
    const auto it = std::ranges::upper_bound(hidden_, l, {}, &std::pair<int, int>::first);
    if (it != hidden_.begin() && std::prev(it)->second >= l) return std::prev(it)->second + 1;
    return l;
}

int DisplayMap::hidden_in(int a, int b) const noexcept {
    int n = 0;
    for (const auto& [f, l] : hidden_) {
        if (f >= b) break;
        n += std::max(0, std::min(l + 1, b) - std::max(f, a));
    }
    return n;
}

const std::vector<DisplayMap::LineEdit>* DisplayMap::find(int l) const noexcept {
    const auto it = std::ranges::lower_bound(lines_, l, {}, &std::pair<int, std::vector<LineEdit>>::first);
    return it != lines_.end() && it->first == l ? &it->second : nullptr;
}

bool DisplayMap::plain(int l) const {
    if (find(l)) return false;
    if (!cells_ || l < 0 || l >= doc_.line_count()) return true;
    const std::string_view s = doc_.line(l);
    const auto look = [s] {
        unsigned wide = 0;   // no early way out: vectorized, a megabyte's line is nothing
        // (0xCC begins U+0300, the first accent that is drawn on the letter before it)
        for (const char c : s) wide |= static_cast<unsigned>(c == '\t') | static_cast<unsigned>(static_cast<unsigned char>(c) >= 0xCC);
        return !wide;
    };
    if (s.size() < 4096) return look();
    // ... once: a frame asks it of the same line a dozen times
    struct Known { std::uint64_t doc = 0; LineStamp stamp; std::string_view text; bool plain = false; };   // (text: compared by place, never read)
    thread_local std::array<Known, 16> known;
    const LineStamp stamp = doc_.stamp(l);
    Known& k = known[static_cast<std::size_t>(l) % known.size()];
    if (k.doc != doc_.id() || k.stamp != stamp || k.text.data() != s.data() || k.text.size() != s.size())
        k = {.doc = doc_.id(), .stamp = stamp, .text = s, .plain = look()};
    return k.plain;
}

std::vector<DisplayMap::LineEdit> DisplayMap::edits(int l) const {
    const auto* v = find(l);
    if (!cells_ || l < 0 || l >= doc_.line_count()) return v ? *v : std::vector<LineEdit>{};
    if (!v && plain(l)) return {};   // most lines: no tab, and nothing from U+0300 up
    const std::string_view s = doc_.line(l);
    std::vector<LineEdit> out;
    std::size_t next = 0;   // in *v
    int col = 0, at = 0, skip_to = 0;   // `at`: the cell `col` shows at
    for (std::size_t i = 0; i < s.size(); ++col) {
        for (; v && next < v->size() && (*v)[next].beg <= col; ++next) {
            out.push_back((*v)[next]);
            at += out.back().width;
            skip_to = std::max(skip_to, out.back().end);
        }
        const auto b = static_cast<unsigned char>(s[i]);
        const auto [c, len] = decode_at(s, i);
        if (col >= skip_to) {
            int w = 1, more = 0;   // `more`: the characters after it that are drawn with it
            if (b == '\t') w = tab_ - at % tab_;
            else if (b >= 0x80) {
                if (two_cells(c)) w = 2;
                // what is read as one is one: a letter and its accents, a face and its skin tone,
                // the people a joiner makes a family, the two letters of a flag. Drawn apart,
                // each part was a glyph of its own in a cell of its own. And a conjunct is one:
                // the consonant after a virama is written with the one before it (न्द, क्ष, স্ত),
                // and the syllable's vowel signs with the two (स्थि: the sign stands before both).
                const bool flag = c >= 0x1F1E6 && c <= 0x1F1FF;
                char32_t last = c, consonant = c;
                bool conjunct = false;
                for (std::size_t j = i + len; j < s.size();) {
                    const auto [n, nlen] = decode_at(s, j);
                    if (flag && more == 0 && n >= 0x1F1E6 && n <= 0x1F1FF) { j += nlen, ++more; break; }
                    if (!joins_before(n)) {
                        const bool same = (n & ~0x7Fu) == (last & ~0x7Fu);
                        const bool joined = same && conjoins(last) && indic_consonant(n);
                        if (joined || (same && conjunct && indic_sign(n))) {
                            if (!joined || conjunct_cell(consonant, n)) ++w;
                            if (joined) consonant = n;
                            conjunct = true;
                            last = n;
                            j += nlen, ++more;
                            continue;
                        }
                        break;
                    }
                    j += nlen, ++more;
                    last = n;
                    if (n == 0xFE0F) w = 2;   // (shown as a picture)
                    if (n == 0x200D && j < s.size()) {   // a joiner takes what follows it too
                        const auto [z, zlen] = decode_at(s, j);
                        if (z >= 0x80) {
                            j += zlen, ++more;
                            if (indic_consonant(z)) ++w, conjunct = true, last = consonant = z;   // क्‍ष: the half form, asked for
                        }
                    }
                }
            } else if (i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) >= 0xCC) {   // a plain letter with an accent
                for (std::size_t j = i + 1; j < s.size();) {
                    const auto [n, nlen] = decode_at(s, j);
                    if (!joins_before(n)) break;
                    j += nlen, ++more;
                    if (n == 0xFE0F) w = 2;   // (a key's cap: 1\uFE0F\u20E3)
                }
            }
            if (b == '\t' || w != 1 || more > 0 || from_elsewhere(c)) out.push_back({.beg = col, .end = col + 1 + more, .width = w, .own = true});
            skip_to = std::max(skip_to, col + 1 + more);
            at += w;
        }
        i += len;
    }
    for (; v && next < v->size(); ++next) out.push_back((*v)[next]);
    return out;
}

int DisplayMap::display_col(int l, int col) const {
    int shift = 0;
    for (const auto& e : edits(l)) {
        if (e.beg > col) break;
        if (e.beg == e.end) { shift += e.width; continue; }        // inserted before col
        if (col < e.end) return e.beg + shift;                      // inside: its start
        shift += e.width - (e.end - e.beg);
    }
    return col + shift;
}

int DisplayMap::buffer_col(int l, int dcol) const {
    int shift = 0;
    for (const auto& e : edits(l)) {
        const int ds = e.beg + shift;   // display column where the edit starts
        if (dcol < ds) break;
        if (dcol < ds + e.width) return e.own && 2 * (dcol - ds) >= e.width ? e.end : e.beg;   // on it: the nearer side
        shift += e.width - (e.end - e.beg);
    }
    return dcol - shift;
}

std::uint64_t DisplayMap::line_hash(int l) const {
    const auto v = edits(l);
    if (v.empty()) return 0;
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (const auto& e : v) {
        h = mix(h, static_cast<std::uint64_t>(e.beg) << 32 | static_cast<std::uint32_t>(e.end));
        h = mix(h, e.face);
        h = mix(h, static_cast<std::uint64_t>(e.handle) << 32 | static_cast<std::uint32_t>(e.width));
        h = mix(h, static_cast<std::uint64_t>(e.px_h));
        for (const char c : e.text) h = mix(h, static_cast<unsigned char>(c));
    }
    return h | 1;
}

} // namespace eemacs::core
