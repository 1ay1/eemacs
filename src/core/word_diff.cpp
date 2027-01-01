#include <eemacs/core/word_diff.hpp>

#include <algorithm>
#include <cstddef>

namespace eemacs::core {

namespace {

struct Token { std::uint32_t beg, end; };

[[nodiscard]] bool word(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return u >= 0x80 || (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || u == '_';
}
[[nodiscard]] bool blank(char c) noexcept { return c == ' ' || c == '\t' || c == '\n'; }

/// Words, runs of blanks, and every other sign by itself.
[[nodiscard]] std::vector<Token> tokens(std::string_view s) {
    std::vector<Token> out;
    for (std::size_t i = 0; i < s.size();) {
        std::size_t e = i + 1;
        if (word(s[i])) while (e < s.size() && word(s[e])) ++e;
        else if (blank(s[i])) while (e < s.size() && blank(s[e])) ++e;
        out.push_back({static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(e)});
        i = e;
    }
    return out;
}

/// The tokens not `kept`, as ranges; what is only blanks between two of them goes with them, and at their ends is left out.
[[nodiscard]] WordDiff::Ranges ranges(std::string_view s, const std::vector<Token>& t, const std::vector<bool>& kept) {
    WordDiff::Ranges out;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (kept[i] || blank(s[t[i].beg])) continue;
        const bool joins = !out.empty() && (out.back().second == t[i].beg || (i > 0 && out.back().second == t[i - 1].beg && blank(s[t[i - 1].beg]) && s.substr(t[i - 1].beg, t[i - 1].end - t[i - 1].beg).find('\n') == std::string_view::npos));
        if (joins) out.back().second = t[i].end;
        else out.emplace_back(t[i].beg, t[i].end);
    }
    return out;
}

} // namespace

WordDiff word_diff(std::string_view a, std::string_view b) {
    constexpr std::size_t kMost = 3000;       // tokens a side
    constexpr std::size_t kTable = 250'000;   // of comparisons: well under a millisecond
    if (a.empty() || b.empty() || a == b) return {};
    const auto x = tokens(a), y = tokens(b);
    if (x.size() > kMost || y.size() > kMost) return {};
    const auto at = [](std::string_view s, Token t) { return s.substr(t.beg, t.end - t.beg); };
    // (how far apart words are is no word: a call laid out over more lines is the same call)
    const auto same = [&](std::size_t i, std::size_t j) { return at(a, x[i]) == at(b, y[j]) || (blank(a[x[i].beg]) && blank(b[y[j].beg])); };
    std::vector<bool> in_x(x.size()), in_y(y.size());
    // what they begin and end with
    std::size_t lo = 0, n = x.size(), m = y.size();
    while (lo < n && lo < m && same(lo, lo)) in_x[lo] = in_y[lo] = true, ++lo;
    while (n > lo && m > lo && same(n - 1, m - 1)) in_x[--n] = in_y[--m] = true;
    // the longest that is in both, in between
    const std::size_t h = n - lo, w = m - lo;
    if (h > 0 && w > 0) {
        if (h * w > kTable) return {};
        std::vector<std::uint16_t> best((h + 1) * (w + 1));
        const auto cell = [&](std::size_t i, std::size_t j) -> std::uint16_t& { return best[i * (w + 1) + j]; };
        for (std::size_t i = h; i-- > 0;)
            for (std::size_t j = w; j-- > 0;)
                cell(i, j) = same(lo + i, lo + j) ? static_cast<std::uint16_t>(cell(i + 1, j + 1) + 1) : std::max(cell(i + 1, j), cell(i, j + 1));
        for (std::size_t i = 0, j = 0; i < h && j < w;) {
            if (same(lo + i, lo + j) && cell(i, j) == cell(i + 1, j + 1) + 1) in_x[lo + i++] = in_y[lo + j++] = true;
            else if (cell(i + 1, j) >= cell(i, j + 1)) ++i;
            else ++j;
        }
    }
    // how much of either is words of both
    const auto shared = [&](std::string_view s, const std::vector<Token>& t, const std::vector<bool>& kept) {
        std::size_t both = 0, all = 0;
        for (std::size_t i = 0; i < t.size(); ++i)
            if (!blank(s[t[i].beg])) all += t[i].end - t[i].beg, both += kept[i] ? t[i].end - t[i].beg : 0;
        return all == 0 ? 0.0 : static_cast<double>(both) / static_cast<double>(all);
    };
    if (std::max(shared(a, x, in_x), shared(b, y, in_y)) < 0.35) return {};
    return {ranges(a, x, in_x), ranges(b, y, in_y)};
}

} // namespace eemacs::core
