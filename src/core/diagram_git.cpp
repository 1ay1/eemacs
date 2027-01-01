// eemacs::core — Mermaid's gitGraph: commits in the order they are written,
// a lane for each branch, and lines that change lanes where no text stands.

#include "diagram_kit.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace eemacs::core::diagram {

namespace {

enum class Shape : std::uint8_t { normal, reverse, highlight, merge, cherry };

struct Commit {
    std::string id;
    std::vector<std::string> tags;
    Shape look = Shape::normal;
    int lane = 0, parent = -1, other = -1;     // `other`: what was merged
    bool named = false;
    Label label;
    std::vector<Label> flags;
    double along = 0;                          // where it stands in time
    double turn = 0, turn2 = 0;                // where the lines from its parents change lanes
};
struct Lane { std::string name; double order = 0; int tip = -1; Label label; int row = 0; double across = 0; };

struct History {
    std::vector<Commit> commits;
    std::vector<Lane> lanes;
};

class Reader {
public:
    Reader(const Source& s, History& out, Problem& problem, Prelude& pre) : o_(out), problem_(problem) {
        o_.lanes.push_back({.name = "main"}), named_["main"] = 0;
        for (const Line& l : s.lines) {
            if (pre.takes(l)) continue;
            if (len(o_.commits) >= kMostNodes || len(o_.lanes) >= kMostGroups) { full_ = true; return; }
            if (!read(l.text)) problem_.at(l);
        }
    }
    [[nodiscard]] bool full() const noexcept { return full_; }

private:
    History& o_;
    Problem& problem_;
    std::map<std::string, int, std::less<>> named_, by_id_;
    int at_ = 0;
    bool full_ = false;

    struct Words { std::string first, id, parent, type; std::vector<std::string> tags; std::optional<double> order; bool good = true; };
    /// `name id: "x" tag:"y" type: REVERSE`, in any order.
    [[nodiscard]] static Words words(std::string_view s) {
        Words w;
        while (!(s = trim(s)).empty()) {
            std::string key;
            const auto value = [&] {
                s = trim(s);
                std::string v;
                if (!s.empty() && s.front() == '"') {
                    const auto end = s.find('"', 1);
                    v = std::string(s.substr(1, end == std::string_view::npos ? end : end - 1));
                    s = end == std::string_view::npos ? std::string_view{} : s.substr(end + 1);
                } else {
                    const auto end = std::min(s.find_first_of(" \t"), s.size());
                    v = std::string(s.substr(0, end)), s = s.substr(end);
                }
                return v;
            };
            const auto n = std::min(s.find_first_of(": \t\""), s.size());
            const auto after = trim(s.substr(n));
            if (n > 0 && after.starts_with(':')) key = std::string(s.substr(0, n)), s = after.substr(1);
            std::string v = value();
            if (key == "id") w.id = std::move(v);
            else if (key == "tag") { if (w.tags.size() < 6 && !v.empty()) w.tags.push_back(std::move(v)); }
            else if (key == "type") w.type = std::move(v);
            else if (key == "parent") w.parent = std::move(v);
            else if (key == "order") { w.order = number(v); w.good = w.good && w.order; }
            else if (key == "msg" || (key.empty() && w.first.empty())) w.first = std::move(v);
            else w.good = false;
        }
        return w;
    }

    [[nodiscard]] bool add(Commit c, const Words& w) {
        c.lane = at_, c.parent = o_.lanes[at_].tip, c.tags.insert(c.tags.end(), w.tags.begin(), w.tags.end());
        bool good = w.good;
        if (w.type == "REVERSE") c.look = Shape::reverse;
        else if (w.type == "HIGHLIGHT") c.look = Shape::highlight;
        else if (!w.type.empty() && w.type != "NORMAL") good = false;
        o_.lanes[at_].tip = len(o_.commits);
        if (!c.id.empty()) by_id_[c.id] = len(o_.commits);
        o_.commits.push_back(std::move(c));
        return good;
    }

    [[nodiscard]] bool read(std::string_view s) {
        const auto word = s.substr(0, s.find_first_of(" \t"));
        const Words w = words(s.substr(word.size()));
        if (word == "commit") return add({.id = w.id.empty() ? w.first : w.id, .named = !w.id.empty() || !w.first.empty()}, w);
        if (word == "branch") {
            if (w.first.empty() || named_.contains(w.first)) return false;
            // where no order is asked for, they stand as they come, before the ones that ask
            const int i = len(o_.lanes);
            o_.lanes.push_back({.name = w.first, .order = w.order.value_or(i * 0.001), .tip = o_.lanes[at_].tip});
            named_[w.first] = i, at_ = i;
            return w.good;
        }
        if (word == "checkout" || word == "switch") {
            const auto it = named_.find(w.first);
            if (it == named_.end()) return false;
            at_ = it->second;
            return w.good;
        }
        if (word == "merge") {
            const auto it = named_.find(w.first);
            if (it == named_.end() || it->second == at_ || o_.lanes[it->second].tip < 0 || o_.lanes[it->second].tip == o_.lanes[at_].tip) return false;
            return add({.id = w.id, .look = Shape::merge, .other = o_.lanes[it->second].tip, .named = !w.id.empty()}, w);
        }
        if (word == "cherry-pick") {
            if (!by_id_.contains(w.id)) return false;
            Commit c{.look = Shape::cherry};
            if (w.tags.empty()) c.tags.push_back("cherry-pick: " + w.id);
            return add(std::move(c), w);
        }
        return false;
    }
};

} // namespace

Figure draw_git(const Source& s, const FigureStyle& st) {
    History h;
    Problem problem;
    Prelude pre(s);
    const Reader reader(s, h, problem, pre);
    if (reader.full()) return failed(std::string(kTooLarge));
    if (h.commits.empty() && h.lanes.size() == 1) return failed(problem.text.empty() ? "There are no commits here yet" : problem.text);
    const bool upright = s.head.starts_with("TB") || s.head.starts_with("BT"), backwards = s.head.starts_with("BT");

    const double px = st.px, k = px / 14, small = px * 0.86, dot = 8 * k;
    std::vector<Lane*> rows;                   // from top to bottom (or left to right)
    for (Lane& l : h.lanes) rows.push_back(&l), l.label = label(st, l.name, px * 0.93, px * 12, true);
    std::ranges::stable_sort(rows, {}, [](const Lane* l) { return l->order; });
    for (int i = 0; i < len(rows); ++i) rows[i]->row = i;

    // a commit's name stands on one side of its lane, its tags on the other: between two lanes there is room for both
    const auto length = [&](const Label& l) { return l.empty() ? 0 : upright ? l.h : l.w; };
    const auto depth = [&](const Label& l) { return l.empty() ? 0 : upright ? l.w : l.h; };
    const double flag_pad = 7 * k, flag_h = small * 1.4 + 5 * k;
    std::vector<double> below(rows.size()), above(rows.size());
    const auto flags_deep = [&](const Commit& c) { double d = 0; for (const Label& f : c.flags) d = upright ? std::max(d, f.w + 2 * flag_pad + 8 * k) : d + flag_h + 3 * k; return d; };
    const auto flags_long = [&](const Commit& c) { double d = 0; for (const Label& f : c.flags) d = upright ? d + flag_h + 3 * k : std::max(d, f.w + 2 * flag_pad); return d; };
    for (Commit& c : h.commits) {
        if (c.named) c.label = label(st, c.id, small, px * (upright ? 16 : 7.5));
        for (const auto& t : c.tags) c.flags.push_back(label(st, fitted(st, plain(t), small, px * 14), small));
        const auto r = static_cast<std::size_t>(h.lanes[c.lane].row);
        below[r] = std::max(below[r], depth(c.label) + 8 * k), above[r] = std::max(above[r], flags_deep(c) + 6 * k);
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const double least = upright ? std::max(44 * k, i > 0 ? (rows[i]->label.w + rows[i - 1]->label.w) / 2 + 30 * k : 0) : 44 * k;
        rows[i]->across = i == 0 ? 0 : rows[i - 1]->across + std::max(least, 2 * dot + 10 * k + below[i - 1] + above[i]);
    }

    // Time, one commit after the other. `low[r]` and `high[r]`: how far the names under lane r and the tags over it
    // go so far; a line that changes lanes does it past all it crosses, and what comes later stays past the line.
    std::vector<double> low(rows.size(), -1e9), high(rows.size(), -1e9);
    std::vector<std::vector<int>> leaves(h.commits.size());   // the first commits of branches that begin here
    for (int i = 0; i < len(h.commits); ++i)
        if (const Commit& c = h.commits[i]; c.parent >= 0 && h.commits[c.parent].lane != c.lane) leaves[c.parent].push_back(i);
    double time = -30 * k;
    const auto cross = [&](int a, int b, auto&& each) {
        if (a > b) std::swap(a, b);
        for (int r = a; r < b; ++r) each(low[r]), each(high[r + 1]);
    };
    for (int i = 0; i < len(h.commits); ++i) {
        Commit& c = h.commits[i];
        const int r = h.lanes[c.lane].row;
        const double half = length(c.label) / 2, flags = flags_long(c) / 2;
        double x = std::max({time + 40 * k, low[r] + half + 9 * k, high[r] + flags + 9 * k});
        if (c.other >= 0) {
            const int from = h.lanes[h.commits[c.other].lane].row;
            double free = -1e9;
            cross(from, r, [&](double v) { free = std::max(free, v); });
            const double keep = std::max(16 * k, (from > r ? half : flags) + 7 * k);
            x = std::max(x, free + 7 * k + keep);
            c.turn2 = x - keep;
            cross(from, r, [&](double& v) { v = std::max(v, c.turn2); });
        }
        c.along = time = x;
        if (!c.label.empty()) low[r] = x + half;
        if (!c.flags.empty()) high[r] = x + flags;
        for (const int kid : leaves[i]) {
            const int to = h.lanes[h.commits[kid].lane].row;
            double turn = x + 16 * k;
            cross(r, to, [&](double v) { turn = std::max(turn, v + 7 * k); });
            h.commits[kid].turn = turn;
        }
        for (const int kid : leaves[i]) {
            const double turn = h.commits[kid].turn;
            cross(r, h.lanes[h.commits[kid].lane].row, [&](double& v) { v = std::max(v, turn); });
            time = std::max(time, turn - 22 * k);
        }
    }
    const double end = (h.commits.empty() ? 40 * k : time) + 34 * k;

    Canvas c(st);
    const auto at = [&](double along, double across) { return upright ? Pt{across, backwards ? -along : along} : Pt{along, across}; };
    const auto pen_of = [&](int lane) { return Paint{.stroke = tone(st, lane), .width = 3.6 * k}; };
    // from one lane to another: along the first, round two corners, along the second
    const auto link = [&](Pt a, Pt b, double turn, const Paint& p) {   // points as (along, across)
        const double way = b.y > a.y ? 1 : -1, r = std::min({11 * k, std::abs(b.y - a.y) / 2, std::max(turn - a.x, 0.0), std::max(b.x - turn, 0.0)});
        const bool sweep = ((way > 0) != upright) != backwards;
        Path d;
        d.move(at(a.x, a.y)).to(at(turn - r, a.y)).arc(r, r, false, sweep, at(turn, a.y + way * r)).to(at(turn, b.y - way * r)).arc(r, r, false, !sweep, at(turn + r, b.y)).to(at(b.x, b.y));
        const Pt u = at(a.x, a.y), v = at(b.x, b.y);
        c.path(d.d(), p, {std::min(u.x, v.x), std::min(u.y, v.y), std::abs(u.x - v.x), std::abs(u.y - v.y)});
    };
    for (int i = 0; i < len(h.lanes); ++i) {
        const Lane& l = h.lanes[i];
        c.on(Canvas::under).line(at(-6 * k, l.across), at(end, l.across), {.stroke = mix(st.ground, st.line, 0.5), .width = 1.1, .dash = "2 5"});
        const double w = l.label.w + 20 * k, high_ = l.label.h + 9 * k;
        const Pt m = upright ? at(-10 * k - high_ / 2, l.across) : Pt{-14 * k - w / 2, l.across};
        const std::string fill = mix(st.ground, tone(st, i), 0.85);
        c.on(Canvas::nodes).rect(round_pt(m, w, high_), 7 * k, {.fill = fill});
        c.on(Canvas::over).text(m, l.label, ink_on(fill, st));
    }
    for (const Commit& m : h.commits) {
        const double across = h.lanes[m.lane].across;
        if (m.parent >= 0) {
            const Commit& p = h.commits[m.parent];
            if (p.lane == m.lane) c.on(Canvas::edges).line(at(p.along, across), at(m.along, across), pen_of(m.lane));
            else link({p.along, h.lanes[p.lane].across}, {m.along, across}, m.turn, pen_of(m.lane));   // under the lane it leaves
        }
        if (m.other >= 0) {
            const Commit& p = h.commits[m.other];
            c.on(Canvas::groups);
            if (p.lane != m.lane) link({p.along, h.lanes[p.lane].across}, {m.along, across}, m.turn2, pen_of(p.lane));
        }
        c.on(Canvas::edges);
    }
    for (const Commit& m : h.commits) {
        const double across = h.lanes[m.lane].across;
        const Pt p = at(m.along, across);
        const std::string hue = tone(st, m.lane), ink = ink_on(hue, st);
        c.on(Canvas::nodes);
        const Paint solid{.fill = hue, .stroke = st.ground, .width = 2};
        switch (m.look) {
            case Shape::normal: c.circle(p, dot, solid); break;
            case Shape::highlight: c.rect(round_pt(p, 2.3 * dot, 2.3 * dot), 3 * k, solid), c.rect(round_pt(p, 1.1 * dot, 1.1 * dot), 2 * k, {.fill = st.ground}); break;
            case Shape::merge: c.circle(p, dot * 1.1, solid), c.circle(p, dot * 0.5, {.fill = st.ground}); break;
            case Shape::reverse: {
                const double r = dot * 0.45;
                c.circle(p, dot * 1.1, solid);
                c.line({p.x - r, p.y - r}, {p.x + r, p.y + r}, {.stroke = ink, .width = 2 * k}), c.line({p.x - r, p.y + r}, {p.x + r, p.y - r}, {.stroke = ink, .width = 2 * k});
                break;
            }
            case Shape::cherry:
                c.circle(p, dot * 1.1, solid);
                c.poly({{p.x - 3 * k, p.y + 2 * k}, {p.x + 0.5 * k, p.y - 5 * k}, {p.x + 3 * k, p.y + 2 * k}}, {.stroke = ink, .width = 1.1 * k}, false);
                c.circle({p.x - 3 * k, p.y + 2.4 * k}, 2.1 * k, {.fill = ink}), c.circle({p.x + 3 * k, p.y + 2.4 * k}, 2.1 * k, {.fill = ink});
                break;
        }
        c.on(Canvas::over);
        if (!m.label.empty()) {
            const std::string dim = mix(st.dim, st.ink, 0.4);
            if (upright) c.text({across + dot + 7 * k, p.y}, m.label, dim, Anchor::start);
            else c.text({p.x, across + dot + 5 * k + m.label.h / 2}, m.label, dim);
        }
        // tags: small flags in the colour nothing else here has
        double up = 0;
        for (const Label& f : m.flags) {
            const double w = f.w + 2 * flag_pad;
            const Pt q = upright ? Pt{across - dot - 7 * k - w / 2, p.y - (len(m.flags) - 1) * (flag_h + 3 * k) / 2 + up} : Pt{p.x, across - dot - 5 * k - flag_h / 2 - up};
            const std::string fill = tint(st, st.tones[2], 0.2);
            c.on(Canvas::nodes).rect(round_pt(q, w, flag_h), 5 * k, {.fill = fill, .stroke = tint(st, st.tones[2], 0.55), .width = 1});
            c.on(Canvas::over).text(q, f, ink_on(fill, st));
            up += flag_h + 3 * k;
        }
    }
    Figure f = c.finish(pre.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
