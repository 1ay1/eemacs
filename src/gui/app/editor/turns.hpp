#pragma once
// eemacs::app — whose turn it is: the viewers' pictures waiting to be read. A
// key held down goes past them faster than they can be, and a large one is a
// hundred megabytes: few are read at once, what is looked at first, and one
// that was gone past before its turn came is never read.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include <eemacs/core/display.hpp>

namespace eemacs::app {

class PictureTurns {
public:
    using Key = std::tuple<std::uint64_t, int, int>;   // (Model::pictures')
    struct Job {
        eemacs::core::ImageSpec spec;
        int w = 0, h = 0;
        [[nodiscard]] Key key() const { return {spec.key, w, h}; }
    };
    static constexpr std::size_t kAtOnce = 2;

    void ask(Job j) { waiting_.push_back(std::move(j)); }

    /// What is on the screen now, and what is read ahead, the most wanted first.
    /// The others waiting are dropped: which.
    [[nodiscard]] std::vector<Key> look(std::vector<Key> shown, std::vector<Key> ahead) {
        shown_ = std::move(shown);
        ahead_ = std::move(ahead);
        std::vector<Key> dropped;
        std::erase_if(waiting_, [&](const Job& j) {
            if (wanted(j.key())) return false;
            dropped.push_back(j.key());
            return true;
        });
        return dropped;
    }
    [[nodiscard]] bool wanted(const Key& k) const { return std::ranges::contains(shown_, k) || std::ranges::contains(ahead_, k); }

    /// The next to read, if one may begin. Reading ahead never takes the last
    /// place: the next key's picture would wait for it.
    [[nodiscard]] std::optional<Job> next() {
        if (waiting_.empty() || reading_.size() >= kAtOnce) return std::nullopt;
        const auto it = std::ranges::min_element(waiting_, {}, [&](const Job& j) { return rank(j.key()); });
        if (std::ranges::contains(ahead_, it->key()) && std::ranges::any_of(reading_, [&](const Key& k) { return !std::ranges::contains(shown_, k); })) return std::nullopt;
        Job j = std::move(*it);
        waiting_.erase(it);
        reading_.push_back(j.key());
        return j;
    }
    /// It was read; false: that one had no turn here.
    bool done(const Key& k) { return std::erase(reading_, k) > 0; }

    [[nodiscard]] std::size_t reading() const { return reading_.size(); }
    [[nodiscard]] std::size_t waiting() const { return waiting_.size(); }

private:
    [[nodiscard]] std::size_t rank(const Key& k) const {
        if (const auto it = std::ranges::find(ahead_, k); it != ahead_.end()) return shown_.size() + static_cast<std::size_t>(it - ahead_.begin());
        return static_cast<std::size_t>(std::ranges::find(shown_, k) - shown_.begin());
    }
    std::vector<Job> waiting_;
    std::vector<Key> reading_, shown_, ahead_;
};

} // namespace eemacs::app
