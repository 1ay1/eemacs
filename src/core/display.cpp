// eemacs::core — DisplayMap: invisible text, display strings, before/after
// strings, as a window shows them.

#include <eemacs/core/display.hpp>

#include <algorithm>
#include <cmath>

#include <eemacs/core/edit.hpp>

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

DisplayMap::Cell DisplayMap::cell_of(int l, int col) const {
    const Rows& r = rows(l);
    const int d = display_col(l, col);
    int k = static_cast<int>(r.next.size());
    while (k > 0 && r.next[static_cast<std::size_t>(k - 1)].col > col) --k;
    return k == 0 ? Cell{0, d} : Cell{k, d - r.next[static_cast<std::size_t>(k - 1)].dcol + r.indent};
}

int DisplayMap::col_at(int l, int row, int x) const {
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
    unsigned wide = 0;   // no early way out: vectorized, a megabyte's line is nothing
    // (0xCC begins U+0300, the first accent that is drawn on the letter before it)
    for (const char c : doc_.line(l)) wide |= static_cast<unsigned>(c == '\t') | static_cast<unsigned>(static_cast<unsigned char>(c) >= 0xCC);
    return !wide;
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
                // each part was a glyph of its own in a cell of its own.
                const bool flag = c >= 0x1F1E6 && c <= 0x1F1FF;
                for (std::size_t j = i + len; j < s.size();) {
                    const auto [n, nlen] = decode_at(s, j);
                    if (flag && more == 0 && n >= 0x1F1E6 && n <= 0x1F1FF) { j += nlen, ++more; break; }
                    if (!joins_before(n)) break;
                    j += nlen, ++more;
                    if (n == 0xFE0F) w = 2;   // (shown as a picture)
                    if (n == 0x200D && j < s.size()) {   // a joiner takes what follows it too
                        const auto [z, zlen] = decode_at(s, j);
                        if (z >= 0x80) j += zlen, ++more;
                    }
                }
            } else if (i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) >= 0xCC) {   // a plain letter with an accent
                for (std::size_t j = i + 1; j < s.size();) {
                    const auto [n, nlen] = decode_at(s, j);
                    if (!joins_before(n)) break;
                    j += nlen, ++more;
                }
            }
            if (b == '\t' || w != 1 || more > 0) out.push_back({.beg = col, .end = col + 1 + more, .width = w, .own = true});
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
