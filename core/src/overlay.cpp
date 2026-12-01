#include <eemacs/core/overlay.hpp>

#include <algorithm>
#include <climits>
#include <optional>

namespace eemacs::core {

// The entries, at their lines as of some base version, sorted and indexed.
// Immutable once built and shared by every version derived from it.
struct Entries {
    std::vector<Overlay> overlays;   // sorted by beg_line
    std::vector<int>     max_end;    // prefix maximum of end_line: lets on() stop early

    explicit Entries(std::vector<Overlay> v) : overlays(std::move(v)) {
        std::ranges::stable_sort(overlays, {}, &Overlay::beg_line);
        max_end.resize(overlays.size());
        int m = INT_MIN;
        for (std::size_t i = 0; i < overlays.size(); ++i) max_end[i] = m = std::max(m, overlays[i].end_line);
    }
};

// A version: shared entries plus the edits made since they were built,
// oldest first. A current line maps to an entry line by undoing the log
// newest-first; an entry line maps forward by replaying it. Lines an edit
// rewrote or joined away hold no overlays afterwards.
struct Overlays::Data {
    struct Edit { int first = 0, removed = 0, shift = 0; };
    std::shared_ptr<const Entries> entries;
    std::vector<Edit>              log;   // short: compacted at kCompactAt

    static constexpr std::size_t kCompactAt = 32;

    [[nodiscard]] std::optional<int> forward(int line) const noexcept {
        for (const Edit& e : log) {
            if (line < e.first) continue;
            if (line <= e.first + e.removed) return std::nullopt;   // rewritten or joined away
            line += e.shift;
        }
        return line;
    }
    [[nodiscard]] std::optional<int> back(int line) const noexcept {
        for (auto it = log.rbegin(); it != log.rend(); ++it) {
            if (line < it->first) continue;
            const int added = it->removed + it->shift;   // new lines after `first`
            if (line <= it->first + added) return std::nullopt;   // written by this edit
            line -= it->shift;
        }
        return line;
    }
    [[nodiscard]] std::vector<Overlay> materialize() const {
        std::vector<Overlay> out;
        out.reserve(entries->overlays.size());
        for (Overlay o : entries->overlays) {
            const auto b = forward(o.beg_line), e = forward(o.end_line);
            if (!b || !e) continue;
            o.beg_line = *b;
            o.end_line = *e;
            out.push_back(o);
        }
        return out;
    }
};

Overlays::Overlays(std::vector<Overlay> overlays) {
    auto d = std::make_shared<Data>();
    d->entries = std::make_shared<const Entries>(std::move(overlays));
    data_ = std::move(d);
}

std::size_t Overlays::size() const noexcept {
    if (!data_) return 0;
    if (data_->log.empty()) return data_->entries->overlays.size();
    std::size_t n = 0;
    for (const Overlay& o : data_->entries->overlays) n += data_->forward(o.beg_line) && data_->forward(o.end_line);
    return n;
}

std::vector<Overlay> Overlays::all() const { return data_ ? data_->materialize() : std::vector<Overlay>{}; }

void Overlays::on(int line, std::vector<OverlayOnLine>& out) const {
    out.clear();
    if (!data_) return;
    const Data& d = *data_;
    const auto entry_line = d.back(line);
    if (!entry_line) return;   // written since: nothing is pinned to it
    const int el = *entry_line;
    const auto& v = d.entries->overlays;
    const auto& max_end = d.entries->max_end;
    for (auto it = std::ranges::upper_bound(v, el, {}, &Overlay::beg_line); it != v.begin();) {
        --it;
        if (max_end[static_cast<std::size_t>(it - v.begin())] < el) break;   // nothing earlier reaches this line
        const Overlay& o = *it;
        if (o.end_line < el) continue;
        if (!d.log.empty() && (!d.forward(o.beg_line) || !d.forward(o.end_line))) continue;   // an end was edited away
        const int b = o.beg_line == el ? o.beg_col : 0;
        const int e = o.end_line == el ? o.end_col : INT_MAX;
        if (e > b) out.push_back({b, e, o.kind});
    }
    std::ranges::sort(out, {}, &OverlayOnLine::beg);
}

void Overlays::density(int lines, int buckets, std::vector<Bucket>& out) const {
    out.assign(static_cast<std::size_t>(std::max(0, buckets)), Bucket{});
    if (!data_ || buckets <= 0 || lines <= 0) return;
    const auto rank = [](OverlayKind k) {
        return k == OverlayKind::error ? 3 : k == OverlayKind::warning ? 2 : k == OverlayKind::note ? 1 : 0;
    };
    const Data& d = *data_;
    for (const Overlay& o : d.entries->overlays) {
        const auto line = d.log.empty() ? std::optional<int>(o.beg_line) : d.forward(o.beg_line);
        if (!line) continue;
        const auto b = static_cast<std::size_t>(
            std::clamp(static_cast<long long>(*line) * buckets / lines, 0LL, static_cast<long long>(buckets - 1)));
        Bucket& k = out[b];
        if (rank(o.kind) == 0) {
            if (k.search < UINT16_MAX) ++k.search;
        } else {
            if (k.problems < UINT16_MAX) ++k.problems;
            if (rank(o.kind) > rank(k.worst)) k.worst = o.kind;
        }
    }
}

Overlays Overlays::edited(int first, int removed, int shift) const {
    if (!data_ || data_->entries->overlays.empty()) return *this;
    auto next = std::make_shared<Data>();
    next->log = data_->log;
    next->log.push_back({first, removed, shift});
    if (next->log.size() < Data::kCompactAt) {
        next->entries = data_->entries;   // shared: a keystroke costs one log entry
    } else {
        next->entries = data_->entries;
        next->entries = std::make_shared<const Entries>(next->materialize());   // compact: replay once
        next->log.clear();
    }
    Overlays out;
    out.data_ = std::move(next);
    return out;
}

}  // namespace eemacs::core
