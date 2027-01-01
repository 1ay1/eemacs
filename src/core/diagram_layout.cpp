// eemacs::core — the layered layout of a diagram's boxes and lines (Sugiyama's):
// lines are made to run one way, every box gets a rank, the ranks are ordered so
// that few lines cross, then each box gets its place along its rank. Ranks and
// places are both found by the network simplex (Gansner et al., "A Technique for
// Drawing Directed Graphs"), which keeps long lines straight. A group none of
// whose boxes is linked to the outside is laid out by itself and then stands as
// one box; the others take part, held together by borders in every rank.
// Inside, ranks always go down; the asked direction is a turn at the end.

#include "diagram_detail.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <queue>

namespace eemacs::core::diagram {

namespace {

constexpr int kMostVertices = 9000;     // boxes and the places where long lines pass ranks

// ── the network simplex ─────────────────────────────────────────────────────

/// Whole numbers r with r[head] - r[tail] >= len, making the sum of
/// weight * (r[head] - r[tail]) small.
class Simplex {
public:
    struct Edge { int tail, head, len, weight; };
    int n = 0;
    std::vector<Edge> edges;
    std::vector<int> r;

    void add(int tail, int head, int length, int weight) { edges.push_back({tail, head, length, weight}); }

    /// `work`: how many steps it may take; what it has then is valid, if not the best. False: a cycle.
    [[nodiscard]] bool solve(long work, bool centre) {
        if (n == 0) return true;
        if (!first_ranks()) return false;
        first_tree();
        index();
        cuts();
        work_ = work;
        for (int e = leaving(); e >= 0 && work_ > 0; e = leaving()) {
            const int f = entering(e);
            if (f < 0) break;
            pivot(e, f);
        }
        if (centre) balance();
        return true;
    }

private:
    std::vector<std::vector<int>> out_, in_, tree_;     // edges at a node
    std::vector<char> is_tree_;
    std::vector<int> cut_, parent_, low_, lim_, at_;    // parent_: the edge to it; at_: the node of each lim
    std::size_t scan_ = 0;
    std::vector<int> tree_edges_;
    long work_ = 0;

    [[nodiscard]] int slack(int e) const { const Edge& d = edges[e]; return r[d.head] - r[d.tail] - d.len; }
    [[nodiscard]] bool below(int v, int top) const { return low_[top] <= lim_[v] && lim_[v] <= lim_[top]; }
    [[nodiscard]] int other(int e, int v) const { return edges[e].tail == v ? edges[e].head : edges[e].tail; }

    [[nodiscard]] bool first_ranks() {
        out_.assign(n, {}), in_.assign(n, {});
        for (int e = 0; e < len(edges); ++e) out_[edges[e].tail].push_back(e), in_[edges[e].head].push_back(e);
        r.assign(n, 0);
        std::vector<int> wait(n), ready;
        for (int v = 0; v < n; ++v)
            if ((wait[v] = len(in_[v])) == 0) ready.push_back(v);
        for (std::size_t i = 0; i < ready.size(); ++i)
            for (const int e : out_[ready[i]]) {
                r[edges[e].head] = std::max(r[edges[e].head], r[ready[i]] + edges[e].len);
                if (--wait[edges[e].head] == 0) ready.push_back(edges[e].head);
            }
        return len(ready) == n;
    }

    /// A tree of edges with no slack: grown from node 0, moving all of it to the nearest node outside.
    void first_tree() {
        tree_.assign(n, {});
        is_tree_.assign(edges.size(), 0);
        std::vector<char> have(n, 0);
        using Entry = std::pair<int, int>;   // the slack but for `moved`, the edge
        std::priority_queue<Entry, std::vector<Entry>, std::greater<>> ahead, behind;
        int moved = 0;
        const auto join = [&](int v) {
            have[v] = 1;
            r[v] -= moved;                   // while the tree moves, its ranks are kept without the move
            for (const int e : out_[v]) if (!have[edges[e].head]) ahead.emplace(r[edges[e].head] - r[v] - edges[e].len, e);
            for (const int e : in_[v]) if (!have[edges[e].tail]) behind.emplace(r[v] - r[edges[e].tail] - edges[e].len, e);
        };
        join(0);
        int unseen = 0;
        for (int count = 1; count < n; ++count) {
            while (!ahead.empty() && have[edges[ahead.top().second].head]) ahead.pop();
            while (!behind.empty() && have[edges[behind.top().second].tail]) behind.pop();
            int e = -1, v = -1;
            if (ahead.empty() && behind.empty()) {   // a part of its own: tied on as it stands
                while (have[unseen]) ++unseen;
                v = unseen;
                e = len(edges);
                edges.push_back({0, v, r[v] - (r[0] + moved), 0});
                is_tree_.push_back(0);
                out_[0].push_back(e), in_[v].push_back(e);
            } else if (behind.empty() || (!ahead.empty() && ahead.top().first - moved <= behind.top().first + moved)) {
                e = ahead.top().second, v = edges[e].head;
                moved += ahead.top().first - moved;
            } else {
                e = behind.top().second, v = edges[e].tail;
                moved -= behind.top().first + moved;
            }
            is_tree_[e] = 1;
            tree_[edges[e].tail].push_back(e), tree_[edges[e].head].push_back(e);
            join(v);
        }
        for (int& x : r) x += moved;
        tree_edges_.clear();
        for (int e = 0; e < len(edges); ++e)
            if (is_tree_[e]) tree_edges_.push_back(e);
    }

    /// Numbers the tree under `top` after its children, from `from` on.
    void number_from(int top, int top_edge, int from) {
        struct Frame { int v; std::size_t next; };
        std::vector<Frame> stack{{top, 0}};
        parent_[top] = top_edge;
        low_[top] = from;
        int k = from;
        while (!stack.empty()) {
            Frame& f = stack.back();
            if (f.next < tree_[f.v].size()) {
                const int e = tree_[f.v][f.next++];
                if (e == parent_[f.v]) continue;
                const int c = other(e, f.v);
                parent_[c] = e;
                low_[c] = k;
                stack.push_back({c, 0});
                continue;
            }
            lim_[f.v] = k;
            at_[k++] = f.v;
            --work_;
            stack.pop_back();
        }
    }

    void index() {
        parent_.assign(n, -1), low_.assign(n, 0), lim_.assign(n, 0), at_.assign(n, 0);
        number_from(0, -1, 0);
    }

    /// An edge's cut value: what flows over the cut its removal makes. The flows inside a
    /// subtree cancel, so it is the sum of what its nodes send less what they get.
    void cuts() {
        cut_.assign(edges.size(), 0);
        std::vector<int> sum(n, 0);
        for (const Edge& e : edges) sum[e.tail] += e.weight, sum[e.head] -= e.weight;
        for (int k = 0; k < n; ++k) {
            const int v = at_[k], e = parent_[v];
            if (e < 0) continue;
            cut_[e] = edges[e].tail == v ? sum[v] : -sum[v];
            sum[other(e, v)] += sum[v];
        }
    }

    [[nodiscard]] int leaving() {
        int best = -1;
        int seen = 0;
        for (std::size_t i = 0; i < tree_edges_.size(); ++i) {
            const std::size_t k = (scan_ + i) % tree_edges_.size();
            const int e = tree_edges_[k];
            if (cut_[e] < 0 && (best < 0 || cut_[e] < cut_[best])) best = e;
            if (best >= 0 && ++seen > 40) { scan_ = k; break; }
        }
        work_ -= seen + 8;
        return best;
    }

    /// The edge with the least slack that goes the other way over the cut of `e`.
    [[nodiscard]] int entering(int e) {
        const int v = parent_[edges[e].tail] == e ? edges[e].tail : edges[e].head;
        const bool tail_side = v == edges[e].tail;
        int best = -1, least = 0;
        for (int k = low_[v]; k <= lim_[v]; ++k) {
            const auto& around = tail_side ? in_[at_[k]] : out_[at_[k]];
            work_ -= len(around);
            for (const int f : around) {
                if (f == e || below(tail_side ? edges[f].tail : edges[f].head, v)) continue;
                if (const int s = slack(f); best < 0 || s < least) best = f, least = s;
            }
            if (best >= 0 && least == 0) break;
        }
        return best;
    }

    void shift(int e, int by) {
        const int v = parent_[edges[e].tail] == e ? edges[e].tail : edges[e].head;
        const int d = v == edges[e].tail ? -by : by;
        for (int k = low_[v]; k <= lim_[v]; ++k) r[at_[k]] += d;
        work_ -= lim_[v] - low_[v];
    }

    void pivot(int e, int f) {
        if (const int s = slack(f); s > 0) shift(e, s);
        const int by = cut_[e];
        const auto climb = [&](int v, int to, bool up) {
            while (!below(to, v)) {
                const int p = parent_[v];
                cut_[p] += (edges[p].tail == v) == up ? by : -by;
                v = other(p, v);
                --work_;
            }
            return v;
        };
        const int top = climb(edges[f].tail, edges[f].head, true);
        (void)climb(edges[f].head, edges[f].tail, false);
        cut_[f] = -by, cut_[e] = 0;
        for (const int v : {edges[e].tail, edges[e].head}) std::erase(tree_[v], e);
        tree_[edges[f].tail].push_back(f), tree_[edges[f].head].push_back(f);
        *std::ranges::find(tree_edges_, e) = f;
        is_tree_[e] = 0, is_tree_[f] = 1;
        number_from(top, parent_[top], low_[top]);
    }

    /// Where a part could stand anywhere in a stretch at the same cost, it stands in the middle.
    void balance() {
        for (int pass = 0; pass < 3; ++pass)
            for (const int e : tree_edges_) {
                if (cut_[e] != 0) continue;
                const int f = entering(e);
                if (f < 0) continue;
                const int by = (slack(f) - slack(e)) / 2;
                if (by != 0) shift(e, by);
            }
    }
};

// ── one connected part ──────────────────────────────────────────────────────

struct Item {
    double w = 0, h = 0;
    int group = -1;
    std::vector<Pt> outline;
    Pt at;
    double before = 0, after = 0, along = 0;   // room for what keeps to its sides, and how much of the rank that takes
    double after_from = 0;                     // out: where the room after it starts, from its middle
};
struct Link {
    int from = 0, to = 0, id = 0, length = 1;
    int from_group = -1, to_group = -1;      // the group whose border it stops at
    double lw = 0, lh = 0;
    std::vector<Pt> curve;
    Pt label;
};
constexpr double kBeside = 22;               // between a box and its note
struct Part { double left = 0, right = 0, top = 0, bottom = 0; };
struct Cluster { int parent = -1; Part pad; double least_w = 0, least_h = 0; Box box; };

/// Adds the straight piece to `p` to a curve.
void straight(std::vector<Pt>& c, Pt p) {
    const Pt a = c.back();
    if (std::abs(a.x - p.x) < 1e-6 && std::abs(a.y - p.y) < 1e-6) return;
    c.push_back({a.x + (p.x - a.x) / 3, a.y + (p.y - a.y) / 3});
    c.push_back({a.x + (p.x - a.x) * 2 / 3, a.y + (p.y - a.y) * 2 / 3});
    c.push_back(p);
}

[[nodiscard]] Pt lerp(Pt a, Pt b, double t) noexcept { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }

/// Cuts from the start of `c` what lies in `b`, up to where it leaves it for good.
void leave_box(std::vector<Pt>& c, const Box& b) {
    const auto inside = [&](Pt p) { return p.x > b.x && p.x < b.right() && p.y > b.y && p.y < b.bottom(); };
    const auto at = [&](std::size_t i, double t) {
        const Pt p = lerp(c[i], c[i + 1], t), q = lerp(c[i + 1], c[i + 2], t), s = lerp(c[i + 2], c[i + 3], t);
        return lerp(lerp(p, q, t), lerp(q, s, t), t);
    };
    if (c.size() < 4 || inside(c.back())) return;
    for (std::size_t i = c.size() - 4;; i -= 3) {
        for (int k = 15; k >= 0; --k) {
            if (!inside(at(i, k / 16.0))) continue;
            double lo = k / 16.0, hi = (k + 1) / 16.0;
            for (int j = 0; j < 20; ++j) {
                const double m = (lo + hi) / 2;
                (inside(at(i, m)) ? lo : hi) = m;
            }
            const Pt p = lerp(c[i], c[i + 1], hi), q = lerp(c[i + 1], c[i + 2], hi), s = lerp(c[i + 2], c[i + 3], hi);
            const Pt pq = lerp(p, q, hi), qs = lerp(q, s, hi);
            std::vector<Pt> rest{lerp(pq, qs, hi), qs, s};
            rest.insert(rest.end(), c.begin() + static_cast<std::ptrdiff_t>(i) + 3, c.end());
            c = std::move(rest);
            return;
        }
        if (i < 3) return;
    }
}

class Layered {
public:
    std::vector<Item> items;
    std::vector<Link> links;
    std::vector<Cluster> groups;
    double node_gap = 36, rank_gap = 50, stem = 11;

    [[nodiscard]] bool run() {
        turn_cycles();
        if (!rank() || !build()) return false;
        order();
        if (!place_across()) return false;
        place_down();
        route();
        return true;
    }

private:
    /// What stands in a layer: a box, or where a line passes, or its label, or (spacer) a group with nothing else there.
    struct Vertex { double left = 0, right = 0, h = 0; int group = -1, item = -1, layer = 0; bool label = false, spacer = false; };
    struct Seg { int a, b, link; };
    struct Loop { int link; double reach; };

    std::vector<char> turned_;
    std::vector<int> rank_;
    std::vector<std::pair<int, int>> range_;             // a group's first and last layer
    std::vector<Vertex> v_;
    std::vector<std::vector<int>> chain_;                // a link's vertices, from its upper end
    std::vector<int> label_vertex_;
    std::vector<Seg> segs_;
    std::vector<std::vector<int>> up_, down_, layers_;
    std::vector<char> label_layer_;
    std::vector<int> pos_, gorder_;
    std::vector<double> x_, top_, bottom_, zone_top_, zone_bottom_;
    std::vector<std::vector<Loop>> loops_;

    [[nodiscard]] bool within(int g, int top) const {
        for (; g >= 0; g = groups[g].parent)
            if (g == top) return true;
        return top < 0;
    }
    [[nodiscard]] int common(int a, int b) const {
        while (a >= 0 && !within(b, a)) a = groups[a].parent;
        return a;
    }

    /// Lines that close a cycle, found walking in the order things were written, are taken as going the other way.
    void turn_cycles() {
        turned_.assign(links.size(), 0);
        std::vector<std::vector<int>> out(items.size());
        std::vector<int> in(items.size(), 0);
        for (int i = 0; i < len(links); ++i)
            if (links[i].from != links[i].to) out[links[i].from].push_back(i), ++in[links[i].to];
        std::vector<char> state(items.size(), 0);
        const auto walk = [&](int from) {
            if (state[from]) return;
            std::vector<std::pair<int, std::size_t>> stack{{from, 0}};
            state[from] = 1;
            while (!stack.empty()) {
                auto& [v, next] = stack.back();
                if (next == out[v].size()) { state[v] = 2; stack.pop_back(); continue; }
                const int e = out[v][next++], to = links[e].to;
                if (state[to] == 1) turned_[e] = 1;
                else if (state[to] == 0) state[to] = 1, stack.emplace_back(to, 0);
            }
        };
        for (int i = 0; i < len(items); ++i) if (in[i] == 0) walk(i);
        for (int i = 0; i < len(items); ++i) walk(i);
    }

    [[nodiscard]] int upper(int l) const { return turned_[l] ? links[l].to : links[l].from; }
    [[nodiscard]] int lower_end(int l) const { return turned_[l] ? links[l].from : links[l].to; }

    [[nodiscard]] bool rank() {
        Simplex s;
        const int n = len(items);
        s.n = n + 2 * len(groups);
        for (int i = 0; i < len(links); ++i) {
            if (links[i].from == links[i].to) continue;
            const int a = items[upper(i)].group, b = items[lower_end(i)].group;
            s.add(upper(i), lower_end(i), std::max(1, links[i].length), a == b && a >= 0 ? 6 : 4);
        }
        // a group's boxes stay on ranks near each other
        for (int i = 0; i < n; ++i)
            if (const int g = items[i].group; g >= 0) s.add(n + 2 * g, i, 0, 0), s.add(i, n + 2 * g + 1, 0, 0);
        for (int g = 0; g < len(groups); ++g) {
            s.add(n + 2 * g, n + 2 * g + 1, 0, 3);
            if (const int p = groups[g].parent; p >= 0) s.add(n + 2 * p, n + 2 * g, 0, 0), s.add(n + 2 * g + 1, n + 2 * p + 1, 0, 0);
        }
        if (!s.solve(8'000'000, false)) return false;
        rank_.assign(s.r.begin(), s.r.begin() + n);
        const int least = *std::ranges::min_element(rank_);
        for (int& r : rank_) r -= least;
        // ranks nothing stands on are left out
        std::vector<int> used(rank_);
        std::ranges::sort(used);
        used.erase(std::ranges::unique(used).begin(), used.end());
        const int all = used.back() + 1;
        if (all > 4 * kMostVertices) return false;
        return true;
    }

    /// The layers: ranks, and between two of them one for the labels when there are any.
    [[nodiscard]] bool build() {
        const int ranks = *std::ranges::max_element(rank_) + 1;
        range_.assign(groups.size(), {ranks, -1});
        for (int i = 0; i < len(items); ++i)
            for (int g = items[i].group; g >= 0; g = groups[g].parent)
                range_[g] = {std::min(range_[g].first, rank_[i]), std::max(range_[g].second, rank_[i])};
        std::vector<char> labels(static_cast<std::size_t>(ranks), 0);
        std::vector<int> gap(links.size(), -1);
        for (int i = 0; i < len(links); ++i) {
            const Link& l = links[i];
            if (l.from == l.to || l.lw <= 0) continue;
            // beside its start, where "yes" and "no" are looked for; but outside the group it starts or ends at
            const int a = rank_[l.from], b = rank_[l.to], step = a < b ? 1 : -1;
            const auto good = [&](int k) {
                for (const int g : {l.from_group, l.to_group})
                    if (g >= 0 && k >= range_[g].first && k < range_[g].second) return false;
                return true;
            };
            int k = a < b ? a : a - 1;
            const int first = k, last = a < b ? b - 1 : b;
            while (k != last && !good(k)) k += step;
            gap[i] = good(k) ? k : first;
            labels[gap[i]] = 1;
        }
        std::vector<int> layer_of(static_cast<std::size_t>(ranks)), label_at(static_cast<std::size_t>(ranks), -1);
        int count = 0;
        label_layer_.clear();
        for (int k = 0; k < ranks; ++k) {
            layer_of[k] = count++, label_layer_.push_back(0);
            if (labels[k]) label_at[k] = count++, label_layer_.push_back(1);
        }
        for (auto& [a, b] : range_)
            if (b >= 0) a = layer_of[a], b = layer_of[b];

        loops_.assign(items.size(), {});
        layers_.assign(count, {});
        const auto add = [&](Vertex v) {
            layers_[v.layer].push_back(len(v_));
            v_.push_back(v);
            return len(v_) - 1;
        };
        for (int i = 0; i < len(items); ++i)
            (void)add({.left = items[i].w / 2, .right = items[i].w / 2, .h = items[i].h, .group = items[i].group, .item = i, .layer = layer_of[rank_[i]]});
        // a line from a box to itself goes round its far side, which makes the box that much wider
        for (int i = 0; i < len(links); ++i) {
            if (links[i].from != links[i].to) continue;
            Vertex& v = v_[links[i].from];
            const double reach = std::max(0.0, v.right - items[links[i].from].w / 2) + std::max(26.0, stem + 14);
            loops_[links[i].from].push_back({i, reach});
            v.right = items[links[i].from].w / 2 + reach + (links[i].lw > 0 ? links[i].lw + 8 : 0);
            v.h = std::max(v.h, links[i].lh);
        }
        for (int i = 0; i < len(items); ++i) {
            items[i].after_from = v_[i].right;
            v_[i].left += items[i].before, v_[i].right += items[i].after, v_[i].h = std::max(v_[i].h, items[i].along);
        }
        chain_.assign(links.size(), {});
        label_vertex_.assign(links.size(), -1);
        for (int i = 0; i < len(links); ++i) {
            const Link& l = links[i];
            if (l.from == l.to) continue;
            const int a = upper(i), b = lower_end(i);
            chain_[i].push_back(a);
            for (int y = layer_of[rank_[a]] + 1; y < layer_of[rank_[b]]; ++y) {
                const auto deepest = [&](int g) {
                    while (g >= 0 && (y < range_[g].first || y > range_[g].second)) g = groups[g].parent;
                    return g;
                };
                const int ga = deepest(items[a].group), gb = deepest(items[b].group);
                Vertex v{.group = within(ga, gb) ? ga : gb, .layer = y};
                if (gap[i] >= 0 && y == label_at[gap[i]]) {
                    v.label = true, v.left = v.right = l.lw / 2 + 4, v.h = l.lh;
                    label_vertex_[i] = len(v_);
                }
                chain_[i].push_back(add(v));
                if (len(v_) > kMostVertices) return false;
            }
            chain_[i].push_back(b);
        }
        for (int g = 0; g < len(groups); ++g)
            for (int y = range_[g].first; y <= range_[g].second; ++y) {
                if (std::ranges::any_of(layers_[y], [&](int v) { return within(v_[v].group, g); })) continue;
                (void)add({.group = g, .layer = y, .spacer = true});
                if (len(v_) > kMostVertices) return false;
            }
        up_.assign(v_.size(), {}), down_.assign(v_.size(), {});
        for (int i = 0; i < len(links); ++i)
            for (std::size_t k = 1; k < chain_[i].size(); ++k) {
                segs_.push_back({chain_[i][k - 1], chain_[i][k], i});
                down_[chain_[i][k - 1]].push_back(chain_[i][k]);
                up_[chain_[i][k]].push_back(chain_[i][k - 1]);
            }
        return true;
    }

    // ── the order within each layer ─────────────────────────────────────────

    [[nodiscard]] long crossings() const {
        long total = 0;
        std::vector<int> ends, tree;
        for (std::size_t y = 0; y + 1 < layers_.size(); ++y) {
            ends.clear();
            for (const int v : layers_[y]) {
                const std::size_t from = ends.size();
                for (const int w : down_[v]) ends.push_back(pos_[w]);
                std::sort(ends.begin() + static_cast<std::ptrdiff_t>(from), ends.end());
            }
            // for each line, those before it that end further on
            tree.assign(layers_[y + 1].size() + 1, 0);
            for (std::size_t i = 0; i < ends.size(); ++i) {
                long before = 0;
                for (int k = ends[i] + 1; k > 0; k -= k & -k) before += tree[k];
                total += static_cast<long>(i) - before;
                for (int k = ends[i] + 1; k < len(tree); k += k & -k) ++tree[k];
            }
        }
        return total;
    }

    void number(int y) { for (int i = 0; i < len(layers_[y]); ++i) pos_[layers_[y][i]] = i; }

    /// Sorts a layer by `key`, each group's vertices together and (when `held`) the groups in their one order.
    void sort_layer(int y, const std::vector<double>& key, bool held, bool from_right) {
        auto& layer = layers_[y];
        struct Entry { double key; int at, id; bool group; };
        if (groups.empty()) {
            std::ranges::sort(layer, [&](int a, int b) { return key[a] != key[b] ? key[a] < key[b] : from_right ? pos_[a] > pos_[b] : pos_[a] < pos_[b]; });
            number(y);
            return;
        }
        std::vector<std::vector<Entry>> kids(groups.size() + 1);
        std::vector<double> sum(groups.size(), 0);
        std::vector<int> count(groups.size(), 0), first(groups.size(), 0);
        for (const int v : layer) {
            kids[static_cast<std::size_t>(v_[v].group + 1)].push_back({key[v], pos_[v], v, false});
            for (int g = v_[v].group; g >= 0; g = groups[g].parent) {
                if (count[g]++ == 0) first[g] = pos_[v];
                sum[g] += key[v];
            }
        }
        for (int g = 0; g < len(groups); ++g)
            if (count[g] > 0) kids[static_cast<std::size_t>(groups[g].parent + 1)].push_back({sum[g] / count[g], first[g], g, true});
        const auto emit = [&](const auto& self, int g, int depth) -> void {
            auto& list = kids[static_cast<std::size_t>(g + 1)];
            if (held) {
                // groups whose keys go against their order meet at the mean of them
                std::vector<Entry*> gs;
                for (Entry& e : list) if (e.group) gs.push_back(&e);
                std::ranges::sort(gs, [&](const Entry* a, const Entry* b) { return gorder_[a->id] < gorder_[b->id]; });
                std::vector<std::pair<double, int>> blocks;
                for (const Entry* e : gs) {
                    blocks.emplace_back(e->key, 1);
                    while (blocks.size() > 1 && blocks[blocks.size() - 2].first >= blocks.back().first) {
                        const auto [k, c] = blocks.back();
                        blocks.pop_back();
                        blocks.back() = {(blocks.back().first * blocks.back().second + k * c) / (blocks.back().second + c), blocks.back().second + c};
                    }
                }
                std::size_t i = 0;
                for (const auto& [k, c] : blocks)
                    for (int j = 0; j < c; ++j, ++i) gs[i]->key = k + 1e-6 * static_cast<double>(j);
            }
            std::ranges::sort(list, [&](const Entry& a, const Entry& b) {
                return a.key != b.key ? a.key < b.key : a.at != b.at ? (a.at < b.at) != from_right : a.id < b.id;
            });
            for (const Entry& e : list) {
                if (!e.group) layer.push_back(e.id);
                else if (depth < 100) self(self, e.id, depth + 1);
            }
        };
        layer.clear();
        emit(emit, -1, 0);
        number(y);
    }

    void sweep(bool down, bool held, bool from_right) {
        std::vector<double> key(v_.size(), 0);
        const int n = len(layers_);
        for (int k = 1; k < n; ++k) {
            const int y = down ? k : n - 1 - k;
            const double scale = static_cast<double>(layers_[down ? y - 1 : y + 1].size()) / static_cast<double>(std::max<std::size_t>(1, layers_[y].size()));
            for (const int v : layers_[y]) {
                const auto& near = down ? up_[v] : down_[v];
                if (near.empty()) { key[v] = pos_[v] * scale; continue; }
                double s = 0;
                for (const int u : near) s += pos_[u];
                key[v] = s / static_cast<double>(near.size());
            }
            sort_layer(y, key, held, from_right);
        }
    }

    /// Neighbours changing places while that takes crossings away.
    void transpose() {
        const auto cross = [&](const std::vector<int>& a, const std::vector<int>& b) {   // a's lines left of b's
            int c = 0;
            for (const int p : a) for (const int q : b) c += pos_[p] > pos_[q];
            return c;
        };
        for (int round = 0; round < 6; ++round) {
            bool better = false;
            for (auto& layer : layers_)
                for (std::size_t i = 0; i + 1 < layer.size(); ++i) {
                    const int a = layer[i], b = layer[i + 1];
                    if (v_[a].group != v_[b].group || up_[a].size() * up_[b].size() + down_[a].size() * down_[b].size() > 4000) continue;
                    if (cross(up_[b], up_[a]) + cross(down_[b], down_[a]) < cross(up_[a], up_[b]) + cross(down_[a], down_[b])) {
                        std::swap(layer[i], layer[i + 1]);
                        std::swap(pos_[a], pos_[b]);
                        better = true;
                    }
                }
            if (!better) break;
        }
    }

    /// One order for the groups, from where they stand now.
    void order_groups() {
        std::vector<double> sum(groups.size(), 0);
        std::vector<int> count(groups.size(), 0);
        for (const auto& layer : layers_)
            for (std::size_t i = 0; i < layer.size(); ++i)
                for (int g = v_[layer[i]].group; g >= 0; g = groups[g].parent) sum[g] += (static_cast<double>(i) + 0.5) / static_cast<double>(layer.size()), ++count[g];
        std::vector<int> all(groups.size());
        std::iota(all.begin(), all.end(), 0);
        std::ranges::stable_sort(all, [&](int a, int b) { return sum[a] * count[b] < sum[b] * count[a]; });
        gorder_.assign(groups.size(), 0);
        for (int i = 0; i < len(all); ++i) gorder_[all[i]] = i;
    }

    void order() {
        // first as a walk along the lines meets them
        std::vector<char> seen(v_.size(), 0);
        for (auto& l : layers_) l.clear();
        const auto walk = [&](int from) {
            std::vector<std::pair<int, std::size_t>> stack;
            const auto visit = [&](int v) { seen[v] = 1; layers_[v_[v].layer].push_back(v); stack.emplace_back(v, 0); };
            if (!seen[from]) visit(from);
            while (!stack.empty()) {
                auto& [v, next] = stack.back();
                if (next == down_[v].size()) { stack.pop_back(); continue; }
                if (const int w = down_[v][next++]; !seen[w]) visit(w);
            }
        };
        for (int v = 0; v < len(v_); ++v) if (up_[v].empty()) walk(v);
        pos_.assign(v_.size(), 0);
        for (int y = 0; y < len(layers_); ++y) number(y);

        const int size = len(v_), sweeps = size < 700 ? 24 : size < 2500 ? 10 : 4;
        auto best = layers_;
        auto best_groups = gorder_;
        long least = -1;
        const auto keep = [&] {
            const long c = crossings();
            if (least >= 0 && c >= least) return false;
            least = c, best = layers_, best_groups = gorder_;
            return true;
        };
        const auto load = [&](const std::vector<std::vector<int>>& from) {
            layers_ = from;
            for (int y = 0; y < len(layers_); ++y) number(y);
        };
        const auto same = [&](bool held) {   // as it is, but with the groups together
            std::vector<double> key(v_.size());
            for (int v = 0; v < size; ++v) key[v] = pos_[v];
            for (int y = 0; y < len(layers_); ++y) sort_layer(y, key, held, false);
        };
        const auto improve = [&](int rounds) {
            int idle = 0;
            for (int i = 0; i < rounds && least != 0 && idle < 8; ++i) {
                sweep(i % 2 == 0, true, i % 4 >= 2);
                transpose();
                idle = keep() ? 0 : idle + 1;
            }
        };
        const auto start = layers_;
        order_groups();
        same(true);
        (void)keep();
        improve(sweeps);
        if (!groups.empty() && least != 0) {
            // and with the groups where the lines alone would have them
            load(start);
            for (int i = 0; i < 6; ++i) sweep(i % 2 == 0, false, false);
            order_groups();
            same(true);
            (void)keep();
            improve(sweeps);
            // and with two neighbours among them changed
            int tries = size < 700 ? 24 : size < 2500 ? 6 : 0;
            for (int a = 0; a < len(groups) && tries > 0 && least != 0; ++a)
                for (int b = a + 1; b < len(groups) && tries > 0 && least != 0; ++b) {
                    if (groups[a].parent != groups[b].parent) continue;
                    --tries;
                    gorder_ = best_groups;
                    std::swap(gorder_[a], gorder_[b]);
                    load(best);
                    same(true);
                    improve(4);
                }
        }
        load(best);
        gorder_ = best_groups;
    }

    // ── places along the layers ─────────────────────────────────────────────

    [[nodiscard]] double gap_between(const Vertex& a, const Vertex& b) const {
        if (a.item >= 0 && b.item >= 0) return node_gap;
        if (a.label || b.label) return 14;
        return a.item >= 0 || b.item >= 0 ? std::max(18.0, node_gap * 0.6) : 16;
    }

    [[nodiscard]] bool place_across() {
        Simplex s;
        const int n = len(v_), first_group = n, first_seg = n + 2 * len(groups);
        s.n = first_seg + len(segs_);
        const auto left = [&](int g) { return first_group + 2 * g; };
        const auto right = [&](int g) { return first_group + 2 * g + 1; };
        const auto units = [](double d) { return static_cast<int>(std::ceil(d * 2 - 1e-6)); };   // half pixels
        std::map<std::pair<int, int>, int> border;           // between borders many layers say the same
        const auto apart = [&](int a, int b, double d) {
            if (a < n || b < n) { s.add(a, b, units(d), 0); return; }
            int& have = border.try_emplace({a, b}, 0).first->second;
            have = std::max(have, units(d));
        };
        for (const auto& layer : layers_) {
            const auto close = [&](int v, int upto) {        // the borders right of v, out to the group `upto`
                int at = v;
                double ext = v_[v].right;
                for (int g = v_[v].group; g != upto; g = groups[g].parent) apart(at, right(g), ext + groups[g].pad.right), at = right(g), ext = 0;
                return std::pair{at, ext};
            };
            const auto open = [&](int v, int from) {
                int at = v;
                double ext = v_[v].left;
                for (int g = v_[v].group; g != from; g = groups[g].parent) apart(left(g), at, ext + groups[g].pad.left), at = left(g), ext = 0;
                return std::pair{at, ext};
            };
            if (layer.empty()) continue;
            (void)open(layer.front(), -1);
            (void)close(layer.back(), -1);
            for (std::size_t i = 1; i < layer.size(); ++i) {
                const int a = layer[i - 1], b = layer[i], g = common(v_[a].group, v_[b].group);
                const auto [x, ex] = close(a, g);
                const auto [y, ey] = open(b, g);
                const bool plain = x == a && y == b, lines = (x == a && v_[a].item < 0) || (y == b && v_[b].item < 0);
                apart(x, y, ex + ey + (plain ? gap_between(v_[a], v_[b]) : lines ? 14 : 24));
            }
        }
        for (const auto& [k, d] : border) s.add(k.first, k.second, d, 0);
        for (int g = 0; g < len(groups); ++g) s.add(left(g), right(g), units(groups[g].least_w), 2);
        for (int i = 0; i < len(segs_); ++i) {
            const bool a = v_[segs_[i].a].item < 0, b = v_[segs_[i].b].item < 0;
            const int w = a && b ? 8 : a || b ? 2 : 1;
            s.add(first_seg + i, segs_[i].a, 0, w);
            s.add(first_seg + i, segs_[i].b, 0, w);
        }
        if (!s.solve(12'000'000, true)) return false;
        x_.resize(v_.size());
        for (int v = 0; v < n; ++v) x_[v] = s.r[v] / 2.0;
        for (int g = 0; g < len(groups); ++g) groups[g].box.x = s.r[left(g)] / 2.0, groups[g].box.w = (s.r[right(g)] - s.r[left(g)]) / 2.0;
        return true;
    }

    void place_down() {
        const int n = len(layers_);
        std::vector<double> tall(n, 0), opens(n, 0), closes(n, 0), slope(n, 0), more(static_cast<std::size_t>(n) + 1, 0);
        for (const Vertex& v : v_) tall[v.layer] = std::max(tall[v.layer], v.h);
        for (int g = 0; g < len(groups); ++g) {
            double t = 0, b = 0;
            for (int p = g; p >= 0 && range_[p].first == range_[g].first; p = groups[p].parent) t += groups[p].pad.top;
            for (int p = g; p >= 0 && range_[p].second == range_[g].second; p = groups[p].parent) b += groups[p].pad.bottom;
            opens[range_[g].first] = std::max(opens[range_[g].first], t);
            closes[range_[g].second] = std::max(closes[range_[g].second], b);
        }
        for (const Seg& s : segs_) slope[v_[s.a].layer] = std::max(slope[v_[s.a].layer], std::abs(x_[s.a] - x_[s.b]));
        top_.assign(n, 0), bottom_.assign(n, 0), zone_top_.assign(n, 0), zone_bottom_.assign(n, 0);
        for (int pass = 0; pass < 2; ++pass) {
            double y = 0;
            for (int i = 0; i < n; ++i) {
                top_[i] = y, bottom_[i] = y + tall[i];
                if (i + 1 == n) break;
                const bool lab = label_layer_[i] || label_layer_[i + 1];
                // a line that goes far to the side gets more height to do it in
                const double ease = std::min(slope[i] * 0.07, 34.0), base = (lab ? std::max(24.0, rank_gap * 0.5) : rank_gap) + ease;
                const double gap = std::max(base, closes[i] + opens[i + 1] + (lab ? 20 : 30) + ease) + more[i + 1];
                zone_top_[i] = bottom_[i] + closes[i];
                y = bottom_[i] + gap;
                zone_bottom_[i] = y - opens[i + 1];
            }
            if (pass == 1) break;
            // a group too short for its title (when ranks go across) pushes the ranks round it away
            bool any = false;
            for (int g = 0; g < len(groups); ++g) {
                const double have = bottom_[range_[g].second] - top_[range_[g].first] + groups[g].pad.top + groups[g].pad.bottom;
                if (groups[g].least_h <= have) continue;
                const double half = (groups[g].least_h - have) / 2;
                any = true;
                more[range_[g].first] = std::max(more[range_[g].first], half);
                more[static_cast<std::size_t>(range_[g].second) + 1] = std::max(more[static_cast<std::size_t>(range_[g].second) + 1], half);
            }
            if (!any) break;
        }
        for (int i = 0; i < len(items); ++i) items[i].at = {x_[i], (top_[v_[i].layer] + bottom_[v_[i].layer]) / 2};
        // a group's box goes round what is in it: inner groups first
        std::vector<int> depth(groups.size(), 0), all(groups.size());
        for (int g = 0; g < len(groups); ++g) for (int p = groups[g].parent; p >= 0; p = groups[p].parent) ++depth[g];
        std::iota(all.begin(), all.end(), 0);
        std::ranges::stable_sort(all, [&](int a, int b) { return depth[a] > depth[b]; });
        std::vector<std::pair<double, double>> span(groups.size(), {1e18, -1e18});
        const auto hold = [&](int g, double a, double b) { if (g >= 0) span[g] = {std::min(span[g].first, a), std::max(span[g].second, b)}; };
        for (const Vertex& v : v_)
            if (v.item >= 0 || v.label) {
                const double mid = (top_[v.layer] + bottom_[v.layer]) / 2;
                hold(v.group, mid - v.h / 2, mid + v.h / 2);
            }
        for (const int g : all) {
            double a = span[g].first - groups[g].pad.top, b = span[g].second + groups[g].pad.bottom;
            if (const double lack = groups[g].least_h - (b - a); lack > 0) a -= lack / 2, b += lack / 2;
            groups[g].box.y = a, groups[g].box.h = b - a;
            hold(groups[g].parent, a, b);
        }
    }

    // ── the lines ───────────────────────────────────────────────────────────

    /// Where a line straight down (side 1) or up (-1) from the box's middle, moved by dx, crosses its outline.
    [[nodiscard]] double edge_of(const Item& it, double dx, int side, bool sideways = false) const {
        const double flat = (sideways ? it.w : it.h) / 2 * side;
        if (it.outline.size() < 3) return flat;
        double best = -1e18;
        for (std::size_t i = 0; i < it.outline.size(); ++i) {
            Pt a = it.outline[i], b = it.outline[(i + 1) % it.outline.size()];
            if (sideways) std::swap(a.x, a.y), std::swap(b.x, b.y);
            if ((dx < a.x && dx < b.x) || (dx > a.x && dx > b.x)) continue;
            const double t = std::abs(b.x - a.x) < 1e-9 ? 0 : (dx - a.x) / (b.x - a.x);
            best = std::max({best, (a.y + (b.y - a.y) * t) * side, t == 0 && std::abs(b.x - a.x) < 1e-9 ? b.y * side : -1e18});
        }
        return best < -1e17 ? flat : best * side;
    }

    /// Where the lines on one side of a box meet it: straight under what they go to where they can, and apart.
    void ports(std::vector<double>& at_a, std::vector<double>& at_b) const {
        struct End { double want; int link; };
        std::vector<std::vector<End>> below(items.size()), above(items.size());
        for (int i = 0; i < len(links); ++i) {
            const auto& c = chain_[i];
            if (c.size() < 2) continue;
            below[c.front()].push_back({x_[c[1]] - x_[c.front()], i});
            above[c.back()].push_back({x_[c[c.size() - 2]] - x_[c.back()], i});
        }
        const auto spread = [&](std::vector<End>& ends, int item, std::vector<double>& out) {
            if (ends.empty()) return;
            const double x = x_[item];
            for (const End& e : ends) out[e.link] = x;
            const int k = len(ends);
            if (k == 1) return;
            const double half = items[item].w / 2, reach = items[item].outline.size() < 3 ? std::max(half - 14, half * 0.6) : half * 0.55;
            double gap = 16;
            if (gap * (k - 1) > 2 * reach) gap = 2 * reach / (k - 1);
            if (gap < 9) return;   // too many for its side: they meet in its middle
            std::ranges::stable_sort(ends, [](const End& a, const End& b) { return a.want < b.want; });
            std::vector<std::pair<double, int>> blocks;      // the nearest places to those wanted that keep the gaps
            for (int i = 0; i < k; ++i) {
                blocks.emplace_back(std::clamp(ends[i].want, -reach, reach) - i * gap, 1);
                while (blocks.size() > 1 && blocks[blocks.size() - 2].first >= blocks.back().first) {
                    const auto [m, c] = blocks.back();
                    blocks.pop_back();
                    blocks.back() = {(blocks.back().first * blocks.back().second + m * c) / (blocks.back().second + c), blocks.back().second + c};
                }
            }
            int i = 0;
            for (const auto& [m, c] : blocks)
                for (int j = 0; j < c; ++j, ++i) {
                    const double lo = -reach + i * gap, hi = reach - (k - 1 - i) * gap;
                    out[ends[i].link] = x + std::clamp(m + i * gap, lo, hi);
                }
        };
        for (int i = 0; i < len(items); ++i) spread(below[i], i, at_a), spread(above[i], i, at_b);
    }

    void route() {
        std::vector<double> at_a(links.size(), 0), at_b(links.size(), 0);
        ports(at_a, at_b);
        for (int i = 0; i < len(links); ++i) {
            const auto& c = chain_[i];
            Link& l = links[i];
            if (c.size() < 2) continue;
            const Item &a = items[c.front()], &b = items[c.back()];
            std::vector<Pt> out{{at_a[i], a.at.y + edge_of(a, at_a[i] - a.at.x, 1)}};
            for (std::size_t k = 1; k < c.size(); ++k) {
                const int y = v_[c[k - 1]].layer;
                const double x0 = out.back().x, x1 = k + 1 == c.size() ? at_b[i] : x_[c[k]];
                if (std::abs(x1 - x0) < 0.01) continue;
                double y0 = zone_top_[y], y1 = zone_bottom_[y];
                // straight out of a box for as long as its mark is
                if (k == 1) y0 = std::max(y0, std::min(out[0].y + (turned_[i] ? stem : 3), y0 + stem));
                if (k + 1 == c.size()) y1 -= turned_[i] ? 3 : stem;
                if (y1 - y0 < 6) y0 = zone_top_[y], y1 = zone_bottom_[y];
                straight(out, {x0, y0});
                const double bend = (y1 - y0) * 0.52;
                out.push_back({x0, y0 + bend}), out.push_back({x1, y1 - bend}), out.push_back({x1, y1});
            }
            straight(out, {at_b[i], b.at.y + edge_of(b, at_b[i] - b.at.x, -1)});
            if (turned_[i]) std::ranges::reverse(out);
            if (l.from_group >= 0) leave_box(out, groups[l.from_group].box);
            if (l.to_group >= 0) std::ranges::reverse(out), leave_box(out, groups[l.to_group].box), std::ranges::reverse(out);
            l.curve = std::move(out);
            if (const int v = label_vertex_[i]; v >= 0) l.label = {x_[v], (top_[v_[v].layer] + bottom_[v_[v].layer]) / 2};
        }
        for (int i = 0; i < len(items); ++i)
            for (const Loop& p : loops_[i]) {
                const Item& it = items[i];
                // straight out and in for as long as its marks are, and a half circle between
                const double q = std::min(it.h * 0.25, 12.0), turn = it.at.x + it.w / 2 + p.reach - q;
                const Pt a{it.at.x + edge_of(it, -q, 1, true), it.at.y - q}, b{it.at.x + edge_of(it, q, 1, true), it.at.y + q};
                std::vector<Pt> out{a};
                straight(out, {turn, a.y});
                out.push_back({turn + q * 4 / 3, a.y}), out.push_back({turn + q * 4 / 3, b.y}), out.push_back({turn, b.y});
                straight(out, b);
                links[p.link].curve = std::move(out);
                links[p.link].label = {it.at.x + it.w / 2 + p.reach + 4 + links[p.link].lw / 2, it.at.y};
            }
    }
};

// ── the whole ───────────────────────────────────────────────────────────────

class Whole {
public:
    explicit Whole(Graph& g) : g_(g) {}

    [[nodiscard]] bool run() {
        const int n = len(g_.groups);
        open_.assign(n, 0);
        for (int i = 0; i < n; ++i)   // a parent comes before its groups: no cycles, whatever the caller gave
            if (g_.groups[i].parent >= i) g_.groups[i].parent = -1;
        for (LayEdge& e : g_.edges) {
            e.curve.clear();
            const int a = home(e.from, e.from_group), b = home(e.to, e.to_group);
            if (!drawable(e)) continue;
            for (int p = a; p >= 0; p = g_.groups[p].parent) if (!within(b, p)) open_[p] = 1;
            for (int p = b; p >= 0; p = g_.groups[p].parent) if (!within(a, p)) open_[p] = 1;
        }
        return level(-1, g_.dir, 0);
    }

private:
    Graph& g_;
    std::vector<char> open_;

    [[nodiscard]] bool within(int g, int top) const {
        for (; g >= 0; g = g_.groups[g].parent)
            if (g == top) return true;
        return top < 0;
    }
    [[nodiscard]] int home(int i, bool group) const { return group ? g_.groups[i].parent : g_.nodes[i].group; }
    /// Not from a group to what is in it.
    [[nodiscard]] bool drawable(const LayEdge& e) const {
        if (e.from_group && !(e.to_group && e.to == e.from) && within(e.to_group ? e.to : g_.nodes[e.to].group, e.from)) return false;
        if (e.to_group && !(e.from_group && e.to == e.from) && within(e.from_group ? e.from : g_.nodes[e.from].group, e.to)) return false;
        return true;
    }
    /// The nearest group round `g` (or itself) that is laid out by itself.
    [[nodiscard]] int closed(int g) const {
        while (g >= 0 && open_[g]) g = g_.groups[g].parent;
        return g;
    }

    void move(int top, Pt by) {
        for (LayNode& n : g_.nodes) {
            if (!within(n.group, top)) continue;
            n.at.x += by.x, n.at.y += by.y;
            for (Beside& s : n.beside) s.box.x += by.x, s.box.y += by.y;
        }
        for (int i = 0; i < len(g_.groups); ++i) if (i != top && within(i, top)) g_.groups[i].box.x += by.x, g_.groups[i].box.y += by.y;
        for (LayEdge& e : g_.edges)
            if (within(home(e.from, e.from_group), top) && within(home(e.to, e.to_group), top)) {
                for (Pt& p : e.curve) p.x += by.x, p.y += by.y;
                e.label.x += by.x, e.label.y += by.y;
            }
    }

    [[nodiscard]] bool level(int top, Dir dir, int depth) {
        if (depth > 60) return false;
        const bool across = dir == Dir::right || dir == Dir::left;
        // what stands here: boxes, and groups laid out by themselves
        struct Thing { int id; bool group; int key; };
        std::vector<Thing> things;
        for (int i = 0; i < len(g_.nodes); ++i)
            if (closed(g_.nodes[i].group) == top) things.push_back({i, false, i});
        std::map<int, Box> inside;
        for (int g = 0; g < len(g_.groups); ++g) {
            if (open_[g] || closed(g_.groups[g].parent) != top) continue;
            if (!level(g, g_.groups[g].dir.value_or(dir), depth + 1)) return false;
            int key = len(g_.nodes);
            Box b{};
            bool any = false;
            const auto take = [&](const Box& o) { if (any) b.take(o); else b = o, any = true; };
            for (int i = 0; i < len(g_.nodes); ++i) {
                if (!within(g_.nodes[i].group, g)) continue;
                key = std::min(key, i), take(g_.nodes[i].box());
                for (const Beside& s : g_.nodes[i].beside) take(s.box);
            }
            for (int i = 0; i < len(g_.groups); ++i) if (i != g && within(i, g)) take(g_.groups[i].box);
            for (const LayEdge& e : g_.edges)
                if (within(home(e.from, e.from_group), g) && within(home(e.to, e.to_group), g) && !e.curve.empty()) {
                    for (const Pt& p : e.curve) take({p.x, p.y, 0, 0});
                    if (e.lw > 0) take(round_pt(e.label, e.lw + 8, e.lh));
                }
            LayGroup& lg = g_.groups[g];
            const double w = std::max(b.w, lg.title_w) + 2 * lg.pad;
            lg.box = {b.cx() - w / 2, b.y - lg.pad - lg.title_h, w, b.h + 2 * lg.pad + lg.title_h};
            inside[g] = lg.box;
            things.push_back({g, true, key});
        }
        std::ranges::stable_sort(things, [](const Thing& a, const Thing& b) { return a.key < b.key; });
        if (things.empty()) return true;
        std::vector<int> node_at(g_.nodes.size(), -1), group_at(g_.groups.size(), -1);
        for (int i = 0; i < len(things); ++i) (things[i].group ? group_at : node_at)[things[i].id] = i;

        // a line to an open group goes to a box in it, and is cut at the group's border
        const auto stand_in = [&](int g, bool leaves) {
            int best = -1;
            std::vector<int> links_in(things.size(), 0);
            for (const LayEdge& e : g_.edges)
                if (!e.from_group && !e.to_group && e.from != e.to && within(g_.nodes[e.from].group, g) && within(g_.nodes[e.to].group, g))
                    if (const int t = node_at[leaves ? e.from : e.to]; t >= 0) ++links_in[t];
            for (int i = 0; i < len(things); ++i) {
                if (!within(home(things[i].id, things[i].group), g)) continue;
                if (best < 0 || (leaves ? links_in[i] <= links_in[best] : links_in[i] < links_in[best])) best = i;
            }
            return best;
        };
        struct Joined { int a, b, edge; };
        std::vector<Joined> joins;
        for (int i = 0; i < len(g_.edges); ++i) {
            const LayEdge& e = g_.edges[i];
            if (!drawable(e)) continue;
            const auto end = [&](int id, bool group, bool leaves) { return !group ? node_at[id] : open_[id] ? (closed(id) == top ? stand_in(id, leaves) : -1) : group_at[id]; };
            const int a = end(e.from, e.from_group, true), b = end(e.to, e.to_group, false);
            if (a >= 0 && b >= 0) joins.push_back({a, b, i});
        }

        // parts that nothing joins are laid out one by one
        std::vector<int> root(things.size() + g_.groups.size());
        std::iota(root.begin(), root.end(), 0);
        const auto find = [&](int i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
        const auto join = [&](int a, int b) { a = find(a), b = find(b); root[std::max(a, b)] = std::min(a, b); };
        for (const Joined& j : joins) join(j.a, j.b);
        for (int i = 0; i < len(things); ++i)
            for (int g = home(things[i].id, things[i].group); g != top && g >= 0; g = g_.groups[g].parent) join(i, len(things) + g);
        std::map<int, std::vector<int>> parts;
        for (int i = 0; i < len(things); ++i) parts[find(i)].push_back(i);

        const auto turn = [&](Pt p) -> Pt {
            switch (dir) {
                case Dir::down: return p;
                case Dir::up: return {p.x, -p.y};
                case Dir::right: return {p.y, p.x};
                case Dir::left: return {-p.y, p.x};
            }
            return p;
        };
        const auto turn_box = [&](const Box& b) {
            const Pt p = turn({b.x, b.y}), q = turn({b.right(), b.bottom()});
            return Box{std::min(p.x, q.x), std::min(p.y, q.y), std::abs(p.x - q.x), std::abs(p.y - q.y)};
        };
        // side by side; in more than one row when that would get too long
        double row = 0, next_row = 0, along = 0;
        const double longest = across ? 900 : 1300;
        for (const auto& [first, members] : parts) {
            Layered l;
            l.node_gap = g_.node_gap, l.rank_gap = g_.rank_gap, l.stem = g_.stem;
            std::vector<int> item_at(things.size(), -1), cluster_at(g_.groups.size(), -1), clusters;
            for (int g = 0; g < len(g_.groups); ++g) {
                if (!open_[g] || closed(g) != top || find(len(things) + g) != first) continue;
                const LayGroup& lg = g_.groups[g];
                const double t = lg.pad + lg.title_h, p = lg.pad;
                const Part pad = dir == Dir::down ? Part{p, p, t, p} : dir == Dir::up ? Part{p, p, p, t} : Part{t, p, p, p};
                cluster_at[g] = len(clusters);
                clusters.push_back(g);
                const double least = lg.title_w + 2 * p;
                const int parent = lg.parent >= 0 && open_[lg.parent] ? cluster_at[lg.parent] : -1;
                l.groups.push_back({.parent = parent, .pad = pad, .least_w = across ? 0 : least, .least_h = across ? least : 0});
            }
            for (const int i : members) {
                const Thing& t = things[i];
                Item it;
                if (t.group) it.w = inside[t.id].w, it.h = inside[t.id].h;
                else {
                    it.w = g_.nodes[t.id].w, it.h = g_.nodes[t.id].h;
                    for (const Pt& p : g_.nodes[t.id].outline) it.outline.push_back(turn(p));
                    for (const Beside& s : g_.nodes[t.id].beside) {
                        (s.after ? it.after : it.before) += kBeside + (across ? s.h : s.w);
                        it.along = std::max(it.along, across ? s.w : s.h);
                    }
                }
                if (across) std::swap(it.w, it.h);
                const int h = home(t.id, t.group);
                it.group = h >= 0 && open_[h] ? cluster_at[h] : -1;
                item_at[i] = len(l.items);
                l.items.push_back(std::move(it));
            }
            for (const Joined& j : joins) {
                if (item_at[j.a] < 0) continue;
                const LayEdge& e = g_.edges[j.edge];
                Link k{.from = item_at[j.a], .to = item_at[j.b], .id = j.edge, .length = std::clamp(e.length, 1, 12)};
                if (e.lw > 0) k.lw = across ? e.lh : e.lw, k.lh = across ? e.lw + 8 : e.lh;
                if (e.from_group && open_[e.from]) k.from_group = cluster_at[e.from];
                if (e.to_group && open_[e.to]) k.to_group = cluster_at[e.to];
                l.links.push_back(std::move(k));
            }
            if (!l.run()) return false;

            Box b{};
            bool any = false;
            const auto take = [&](const Box& o) { if (any) b.take(o); else b = o, any = true; };
            for (const Item& it : l.items) {
                const double lo = it.w / 2 + it.before, hi = it.after > 0 ? it.after_from + it.after : it.w / 2, h = std::max(it.h, it.along);
                take({it.at.x - lo, it.at.y - h / 2, lo + hi, h});
            }
            for (const Cluster& c : l.groups) take(c.box);
            for (const Link& k : l.links) {
                for (const Pt& p : k.curve) take({p.x, p.y, 0, 0});
                if (k.lw > 0) take(round_pt(k.label, k.lw, k.lh));
            }
            if (along > 0 && along + b.w > longest) along = 0, row = next_row;
            const Pt by{along - b.x, row - b.y};
            along += b.w + g_.node_gap * 1.3;
            next_row = std::max(next_row, row + b.h + g_.rank_gap);
            const auto place = [&](Pt p) { return turn({p.x + by.x, p.y + by.y}); };
            for (std::size_t m = 0; m < members.size(); ++m) {
                const Thing& t = things[members[m]];
                const Pt at = place(l.items[m].at);
                if (!t.group) {
                    g_.nodes[t.id].at = at;
                    const Item& it = l.items[m];
                    double lo = it.at.x - it.w / 2, hi = it.at.x + it.after_from;
                    for (Beside& s : g_.nodes[t.id].beside) {
                        const double w = across ? s.h : s.w, h = across ? s.w : s.h;
                        const double x = s.after ? hi + kBeside : lo - kBeside - w;
                        (s.after ? hi : lo) = s.after ? x + w : x;
                        s.box = turn_box({x + by.x, it.at.y - h / 2 + by.y, w, h});
                    }
                    continue;
                }
                const Pt d{at.x - inside[t.id].cx(), at.y - inside[t.id].cy()};
                move(t.id, d);
                g_.groups[t.id].box.x += d.x, g_.groups[t.id].box.y += d.y;
            }
            for (std::size_t c = 0; c < clusters.size(); ++c) {
                Box o = l.groups[c].box;
                o.x += by.x, o.y += by.y;
                g_.groups[clusters[c]].box = turn_box(o);
            }
            for (const Link& k : l.links) {
                LayEdge& e = g_.edges[k.id];
                for (const Pt& p : k.curve) e.curve.push_back(place(p));
                e.label = place(k.label);
            }
        }
        return true;
    }
};

} // namespace

std::optional<Dir> direction(std::string_view s) noexcept {
    s = trim(s);
    if (s == "TB" || s == "TD" || s == "v") return Dir::down;
    if (s == "BT" || s == "^") return Dir::up;
    if (s == "LR" || s == ">") return Dir::right;
    if (s == "RL" || s == "<") return Dir::left;
    return std::nullopt;
}

bool lay_out(Graph& g) {
    if (len(g.nodes) > kMostNodes || len(g.edges) > kMostEdges || len(g.groups) > kMostGroups) return false;
    return Whole(g).run();
}

Box Graph::bounds() const noexcept {
    Box b{};
    bool any = false;
    const auto take = [&](const Box& o) { if (any) b.take(o); else b = o, any = true; };
    for (const auto& n : nodes) {
        take(n.box());
        for (const Beside& s : n.beside) take(s.box);
    }
    for (const auto& gr : groups) take(gr.box);
    return b;
}

Pt title_place(const Graph& g, int group) {
    const LayGroup& lg = g.groups[group];
    const Box& b = lg.box;
    const double w = lg.title_w, y = b.y + lg.title_h / 2 + 6, lo = b.x + 12, hi = b.right() - 12 - w;
    // where lines pass the strip it stands in
    std::vector<std::pair<double, double>> taken;
    for (const LayEdge& e : g.edges)
        for (std::size_t i = 0; i + 3 < e.curve.size(); i += 3)
            for (int k = 0; k <= 12; ++k) {
                const double t = k / 12.0;
                const Pt p = lerp(e.curve[i], e.curve[i + 1], t), q = lerp(e.curve[i + 1], e.curve[i + 2], t), s = lerp(e.curve[i + 2], e.curve[i + 3], t);
                const Pt at = lerp(lerp(p, q, t), lerp(q, s, t), t);
                if (at.y > b.y - 12 && at.y < b.y + lg.title_h + 14 && at.x > b.x && at.x < b.right()) taken.emplace_back(at.x - 6, at.x + 6);
            }
    std::ranges::sort(taken);
    double x = lo;
    for (const auto& [from, to] : taken)
        if (from < x + w && to > x) x = to;
    return {x <= hi ? x : lo, y};
}

} // namespace eemacs::core::diagram
