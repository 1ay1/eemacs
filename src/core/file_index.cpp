// eemacs::core — FileIndex: Quick Open over a big project.

#include <eemacs/core/file_index.hpp>

#include <algorithm>
#include <climits>
#include <thread>

#include <eemacs/core/fuzzy.hpp>

namespace eemacs::core {

namespace {

[[nodiscard]] constexpr char low(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

/// One bit per letter and digit, the rest share: a path without a bit of the
/// query's can't match.
[[nodiscard]] constexpr std::uint64_t bit(char c) noexcept {
    c = low(c);
    if (c >= 'a' && c <= 'z') return 1ull << (c - 'a');
    if (c >= '0' && c <= '9') return 1ull << (26 + c - '0');
    return 1ull << (36 + static_cast<unsigned char>(c) % 28);
}

[[nodiscard]] constexpr bool word_start(std::string_view t, std::size_t i) noexcept {
    if (i == 0) return true;
    const char p = t[i - 1], c = t[i];
    return p == '/' || p == '_' || p == '-' || p == '.' || p == ' ' || (p >= 'a' && p <= 'z' && c >= 'A' && c <= 'Z');
}

/// core::fuzzy's score, without the matches (`q`: lower case, no spaces);
/// INT_MIN when it doesn't match.
[[nodiscard]] int score(std::string_view t, std::string_view q) noexcept {
    int best = INT_MIN;
    for (std::size_t start = 0; start < t.size(); ++start) {
        if (low(t[start]) != q[0]) continue;
        int s = 0, prev = -1, run = 0;
        std::size_t ti = start;
        for (const char c : q) {
            while (ti < t.size() && low(t[ti]) != c) ++ti;
            if (ti == t.size()) return best;   // nor from any later start
            const int at = static_cast<int>(ti);
            s += 10 + (word_start(t, ti) ? 15 : 0);
            run = prev >= 0 && at == prev + 1 ? run + 1 : 0;
            if (prev >= 0) s += run > 0 ? std::min(26, 2 + 6 * run) : -std::min(10, at - prev - 1);
            prev = at;
            ++ti;
        }
        best = std::max(best, s - static_cast<int>(start) / 3 - static_cast<int>(t.size()) / 12);
    }
    return best;
}

} // namespace

FileIndex::FileIndex(std::string list, char end) : text_(std::move(list)) {
    const std::string_view all = text_;
    for (std::size_t at = 0; at < all.size();) {
        const std::size_t stop = std::min(all.find(end, at), all.size());
        const std::string_view path = all.substr(at, stop - at);
        if (!path.empty()) {
            const auto slash = path.rfind('/');
            std::uint64_t letters = 0;
            for (const char c : path) letters |= bit(c);
            files_.push_back({static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(path.size()),
                              static_cast<std::uint32_t>(slash == std::string_view::npos ? 0 : slash + 1), letters});
        }
        at = stop + 1;
    }
}

FileIndex::Hits FileIndex::rank(std::string_view query, std::size_t limit) const {
    const std::string_view all = text_;
    const auto path = [&](const File& f) { return all.substr(f.at, f.size); };
    std::string q;
    std::uint64_t need = 0;
    for (const char c : query)
        if (c != ' ') q += low(c), need |= bit(c);
    Hits out;
    if (q.empty()) {
        out.total = files_.size();
        for (std::size_t i = 0; i < files_.size() && i < limit; ++i) out.best.push_back({path(files_[i]), {}});
        return out;
    }

    const bool folders = q.contains('/');   // "src/ma": asked for by folder
    struct Scored { int score; std::uint32_t file; };
    const auto better = [](const Scored& a, const Scored& b) { return a.score != b.score ? a.score > b.score : a.file < b.file; };
    const auto some = [&](std::size_t from, std::size_t to, std::vector<Scored>& hits) {
        for (std::size_t i = from; i < to; ++i) {
            const File& f = files_[i];
            if ((f.letters & need) != need) continue;
            const std::string_view p = path(f);
            const int on_name = score(p.substr(f.name), q), on_path = f.name == 0 ? INT_MIN : score(p, q);
            // letters scattered over the folders' names are noise
            if (on_name == INT_MIN && (on_path == INT_MIN || (!folders && on_path < 25 * static_cast<int>(q.size())))) continue;
            hits.push_back({std::max(on_name == INT_MIN ? INT_MIN : on_name + 12, on_path), static_cast<std::uint32_t>(i)});
        }
    };
    const std::size_t threads = files_.size() < 6000 ? 1 : std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 8);
    std::vector<std::vector<Scored>> parts(threads);
    {
        std::vector<std::jthread> pool;
        const std::size_t step = files_.size() / threads + 1;
        for (std::size_t k = 1; k < threads; ++k)
            pool.emplace_back([&, k] { some(k * step, std::min(files_.size(), (k + 1) * step), parts[k]); });
        some(0, std::min(files_.size(), step), parts[0]);
    }
    std::vector<Scored> hits = std::move(parts[0]);
    for (std::size_t k = 1; k < threads; ++k) hits.insert(hits.end(), parts[k].begin(), parts[k].end());
    out.total = hits.size();
    const auto top = static_cast<std::ptrdiff_t>(std::min(limit, hits.size()));
    std::partial_sort(hits.begin(), hits.begin() + top, hits.end(), better);
    for (std::ptrdiff_t i = 0; i < top; ++i) {
        const File& f = files_[hits[static_cast<std::size_t>(i)].file];
        const std::string_view p = path(f);
        Hit h{p, {}};
        if (auto m = fuzzy(p.substr(f.name), q)) {
            for (const int at : m->matches) h.matches.push_back(at + static_cast<int>(f.name));
        } else if (auto on = fuzzy(p, q)) {
            h.matches = std::move(on->matches);
        }
        out.best.push_back(std::move(h));
    }
    return out;
}

} // namespace eemacs::core
