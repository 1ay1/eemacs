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

std::shared_ptr<const DisplayMap> DisplayMap::build(std::span<const DisplayEdit> edits, const Document& doc) {
    auto m = std::make_shared<DisplayMap>();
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

int DisplayMap::extra_rows(int l) const noexcept {
    const auto it = std::ranges::lower_bound(extra_, l, {}, &std::pair<int, int>::first);
    return it != extra_.end() && it->first == l ? it->second : 0;
}

int DisplayMap::extra_in(int a, int b) const noexcept {
    int n = 0;
    for (auto it = std::ranges::lower_bound(extra_, a, {}, &std::pair<int, int>::first); it != extra_.end() && it->first < b; ++it)
        if (!hidden(it->first)) n += it->second;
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

std::span<const DisplayMap::LineEdit> DisplayMap::edits(int l) const noexcept {
    const auto* v = find(l);
    return v ? std::span<const LineEdit>(*v) : std::span<const LineEdit>{};
}

int DisplayMap::display_col(int l, int col) const noexcept {
    const auto* v = find(l);
    if (!v) return col;
    int shift = 0;
    for (const auto& e : *v) {
        if (e.beg > col) break;
        if (e.beg == e.end) { shift += e.width; continue; }        // inserted before col
        if (col < e.end) return e.beg + shift;                      // inside: its start
        shift += e.width - (e.end - e.beg);
    }
    return col + shift;
}

int DisplayMap::buffer_col(int l, int dcol) const noexcept {
    const auto* v = find(l);
    if (!v) return dcol;
    int shift = 0;
    for (const auto& e : *v) {
        const int ds = e.beg + shift;   // display column where the edit starts
        if (dcol < ds) break;
        if (dcol < ds + e.width) return e.beg;                      // on the shown text: its position
        shift += e.width - (e.end - e.beg);
    }
    return dcol - shift;
}

std::uint64_t DisplayMap::line_hash(int l) const noexcept {
    const auto* v = find(l);
    if (!v) return 0;
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (const auto& e : *v) {
        h = mix(h, static_cast<std::uint64_t>(e.beg) << 32 | static_cast<std::uint32_t>(e.end));
        h = mix(h, e.face);
        h = mix(h, static_cast<std::uint64_t>(e.handle) << 32 | static_cast<std::uint32_t>(e.width));
        h = mix(h, static_cast<std::uint64_t>(e.px_h));
        for (const char c : e.text) h = mix(h, static_cast<unsigned char>(c));
    }
    return h | 1;
}

} // namespace eemacs::core
