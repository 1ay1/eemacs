// eemacs::core — fuzzy matching for Quick Open.

#include <eemacs/core/fuzzy.hpp>

#include <algorithm>
#include <cctype>

namespace eemacs::core {

namespace {

[[nodiscard]] char lower(char c) noexcept { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

[[nodiscard]] bool word_start(std::string_view t, std::size_t i) noexcept {
    if (i == 0) return true;
    const char p = t[i - 1], c = t[i];
    if (p == '/' || p == '_' || p == '-' || p == '.' || p == ' ') return true;
    return std::islower(static_cast<unsigned char>(p)) && std::isupper(static_cast<unsigned char>(c));
}

/// Greedy alignment with the first query character pinned at `start`.
[[nodiscard]] std::optional<FuzzyMatch> align(std::string_view t, std::string_view q, std::size_t start) {
    FuzzyMatch m;
    std::size_t ti = start;
    int prev = -1, run = 0;
    for (const char qc : q) {
        if (qc == ' ') continue;
        const char lq = lower(qc);
        while (ti < t.size() && lower(t[ti]) != lq) ++ti;
        if (ti == t.size()) return std::nullopt;
        const int at = static_cast<int>(ti);
        int s = 10;
        if (word_start(t, ti)) s += 15;
        // letters together count more the longer the run: "main" is main.c, not
        // macro_include, while "ta" is still TextArea
        run = prev >= 0 && at == prev + 1 ? run + 1 : 0;
        if (prev >= 0) s += run > 0 ? std::min(26, 2 + 6 * run) : -std::min(10, at - prev - 1);
        m.score += s;
        m.matches.push_back(at);
        prev = at;
        ++ti;
    }
    m.score -= static_cast<int>(start) / 3;            // matches that start early read best
    m.score -= static_cast<int>(t.size()) / 12;        // and shorter names win ties
    return m;
}

} // namespace

std::optional<FuzzyMatch> fuzzy(std::string_view text, std::string_view query) {
    const auto first = query.find_first_not_of(' ');
    if (first == std::string_view::npos) return FuzzyMatch{};
    const char fc = lower(query[first]);
    std::optional<FuzzyMatch> best;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (lower(text[i]) != fc) continue;
        if (auto m = align(text, query, i); m && (!best || m->score > best->score)) best = std::move(m);
    }
    return best;
}

} // namespace eemacs::core
