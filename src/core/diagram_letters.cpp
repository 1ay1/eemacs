// Diagrams of boxes and lines in letters, for a terminal. The layered layout
// says where the boxes go; here they are moved to whole cells, and each line
// is led round them along rows and columns, with as few turns and crossings
// as it can have.

#include "diagram_letters.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <queue>

namespace eemacs::core::diagram {

// ── the sheet ───────────────────────────────────────────────────────────────

void Sheet::put(int x, int y, std::string_view s, Tone t) {
    for (std::size_t i = 0; i < s.size();) {
        std::size_t n = 1;
        while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) ++n;
        const auto g = s.substr(i, n);
        i += n;
        const int w = wide_(g);
        if (w <= 0) {   // an accent: it stands on the letter before it
            if (in(x - 1, y)) cell(x - 1, y).g += g;
            continue;
        }
        if (in(x, y) && x + w <= w_) {
            cell(x, y) = {std::string(g), t, false};
            for (int k = 1; k < w; ++k) cell(x + k, y) = {"", t, true};
        }
        x += w;
    }
}

void Sheet::box(const Cells& b, const Frame6& f, Tone t) {
    for (int x = b.x + 1; x < b.x1; ++x) put(x, b.y, f.across, t), put(x, b.y1, f.across, t);
    for (int y = b.y + 1; y < b.y1; ++y) put(b.x, y, f.down, t), put(b.x1, y, f.down, t);
    put(b.x, b.y, f.tl, t), put(b.x1, b.y, f.tr, t), put(b.x, b.y1, f.bl, t), put(b.x1, b.y1, f.br, t);
}

void Sheet::centred(int x, int x1, int y, const std::vector<std::string>& text, Tone t) {
    for (const auto& l : text) put(x + std::max(0, (x1 - x + 1 - wide_(l)) / 2), y++, l, t);
}

Letters Sheet::done() const {
    int x0 = w_, x1 = -1, y0 = h_, y1 = -1;
    for (int y = 0; y < h_; ++y)
        for (int x = 0; x < w_; ++x)
            if (cell(x, y).t != Tone::space) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    Letters out;
    out.w = std::max(0, x1 - x0 + 1);
    for (int y = y0; y <= y1; ++y) {
        auto& row = out.rows.emplace_back();
        int last = x1;
        while (last >= x0 && cell(last, y).t == Tone::space) --last;
        for (int x = x0; x <= last; ++x) {
            const Cell& c = cell(x, y);
            if (c.tail) continue;
            if (row.empty() || row.back().tone != c.t) row.push_back({{}, c.t});
            row.back().text += c.g.empty() ? " " : c.g;
        }
    }
    return out;
}

int widest(const std::vector<std::string>& text, const Wide& wide) {
    int w = 0;
    for (const auto& l : text) w = std::max(w, wide(l));
    return w;
}

// ── what a kind hands over ──────────────────────────────────────────────────

std::vector<std::string> Sketch::lines(const Label& l) {
    std::vector<std::string> out;
    for (const auto& line : l.lines) {
        std::string s;
        for (const Run& r : line) s += r.text;
        out.push_back(std::move(s));
    }
    while (!out.empty() && trim(out.back()).empty()) out.pop_back();
    return out;
}

std::vector<Sketch::Row> Sketch::rows(const Label& l, bool strong, bool left) {
    std::vector<Row> out;
    for (auto& s : lines(l)) out.push_back({std::move(s), false, left, strong});
    return out;
}

void Sketch::take(const Graph& g) {
    dir = g.dir;
    for (const LayNode& n : g.nodes) nodes.push_back({.group = n.group});
    for (const LayGroup& p : g.groups) groups.push_back({.parent = p.parent, .dir = p.dir});
    for (const LayEdge& e : g.edges) edges.push_back({.from = e.from, .to = e.to, .from_group = e.from_group, .to_group = e.to_group, .length = e.length});
}

namespace {

constexpr double kX = 8, kY = 16;          // a cell, as the layout measures

// ── the ways between boxes ──────────────────────────────────────────────────

enum Way : std::uint8_t { up, down, left, right };
constexpr std::array<int, 4> kDx{0, 0, -1, 1}, kDy{-1, 1, 0, 0};
[[nodiscard]] constexpr int back(int d) noexcept { return d ^ 1; }
[[nodiscard]] constexpr bool upright(int d) noexcept { return d < 2; }
[[nodiscard]] constexpr int bit(int d) noexcept { return 1 << d; }

struct Route { std::vector<std::pair<int, int>> cells; int out = 0, in = 0; };   // the ways it leaves one box and enters the other

class Roads {
public:
    Roads(int w, int h) : w_(w), h_(h), land_(static_cast<std::size_t>(w * h)), first_(land_.size(), -1), mask_(land_.size()), busy_(land_.size()) {}

    enum Land : std::uint8_t { free, wall, border_across, border_down };
    void set(int x, int y, Land l) { if (in(x, y)) land_[at(x, y)] = l; }
    [[nodiscard]] bool in(int x, int y) const noexcept { return x >= 0 && y >= 0 && x < w_ && y < h_; }
    [[nodiscard]] std::size_t at(int x, int y) const noexcept { return static_cast<std::size_t>(y * w_ + x); }
    [[nodiscard]] Land land(int x, int y) const { return in(x, y) ? land_[at(x, y)] : wall; }
    [[nodiscard]] int mask(int x, int y) const { return in(x, y) ? mask_[at(x, y)] : 0; }
    [[nodiscard]] int first(int x, int y) const { return in(x, y) ? first_[at(x, y)] : -1; }
    [[nodiscard]] bool shared(int x, int y) const { return in(x, y) && busy_[at(x, y)] != 0; }

    /// May two edges run together where they start, or where they end?
    std::function<bool(int, int)> together;
    /// Has an edge a text, which wants a stretch of the way for itself?
    std::function<bool(int)> says;

    [[nodiscard]] std::optional<Route> lead(int edge, const Cells& a, const Cells& b, Dir dir, bool self, long& effort) {
        struct Step { float cost; int state; bool operator<(const Step& o) const noexcept { return cost > o.cost; } };
        std::priority_queue<Step> todo;
        const std::size_t n = land_.size() * 4;
        if (best_.size() != n) best_.assign(n, 0), from_.assign(n, -1), seen_.assign(n, 0);
        ++round_;
        std::vector<std::pair<int, float>> goals;
        // the sides that look at the other box, those along the diagram's way first
        const auto side = [&](const Cells& p, const Cells& q, int d) {
            const bool looks = d == up ? q.y1 < p.y : d == down ? q.y > p.y1 : d == left ? q.x1 < p.x : q.x > p.x1;
            const bool along = upright(d) == (dir == Dir::down || dir == Dir::up);
            return self ? (d == right || d == down ? 1.0F : 8.0F) : looks ? (along ? 0.0F : 4.0F) : along ? 16.0F : 10.0F;
        };
        const auto doors = [&](const Cells& p, const Cells& q, auto&& use) {
            for (int d = 0; d < 4; ++d) {
                const float base = side(p, q, d);
                const bool across = upright(d);
                const int lo = across ? p.x : p.y, hi = across ? p.x1 : p.y1, mid = across ? p.cx() : p.cy();
                for (int k = lo; k <= hi; ++k) {
                    if (hi - lo >= 2 && (k == lo || k == hi)) continue;   // not at a corner
                    const int x = across ? k : d == left ? p.x - 1 : p.x1 + 1, y = !across ? k : d == up ? p.y - 1 : p.y1 + 1;
                    if (in(x, y)) use(x, y, d, base + static_cast<float>(std::abs(k - mid)) * (across ? 0.7F : 1.4F));
                }
            }
        };
        const auto offer = [&](int state, int prev, float cost) {
            const auto s = static_cast<std::size_t>(state);
            if (seen_[s] == round_ && best_[s] <= cost) return;
            seen_[s] = round_, best_[s] = cost, from_[s] = prev;
            todo.push({cost, state});
        };
        doors(a, b, [&](int x, int y, int d, float cost) { offer(static_cast<int>(at(x, y)) * 4 + d, -1, cost); });
        doors(b, a, [&](int x, int y, int d, float cost) { goals.emplace_back(static_cast<int>(at(x, y)) * 4 + back(d), cost); });
        std::ranges::sort(goals);
        float found = std::numeric_limits<float>::max();
        int last = -1;
        while (!todo.empty()) {
            const auto [cost, state] = todo.top();
            todo.pop();
            if (cost > best_[static_cast<std::size_t>(state)]) continue;
            if (cost >= found) break;
            if (--effort < 0) return std::nullopt;
            const int d = state % 4, x = state / 4 % w_, y = state / 4 / w_;
            const bool starts = from_[static_cast<std::size_t>(state)] < 0;
            if (const auto g = std::ranges::lower_bound(goals, state, {}, &std::pair<int, float>::first); g != goals.end() && g->first == state)
                if (const auto c = pass(edge, x, y, d, d, true)) if (cost + g->second + *c < found) found = cost + g->second + *c, last = state;
            for (int to = 0; to < 4; ++to) {
                if (to == back(d)) continue;
                const int nx = x + kDx[to], ny = y + kDy[to];
                if (!in(nx, ny) || land(nx, ny) == wall) continue;
                const auto c = pass(edge, x, y, d, to, starts);
                if (!c) continue;
                offer(static_cast<int>(at(nx, ny)) * 4 + to, state, cost + *c + (to == d ? 0.0F : 6.0F));
            }
        }
        if (last < 0) return std::nullopt;
        Route r;
        r.in = last % 4;
        for (int s = last; s >= 0; s = from_[static_cast<std::size_t>(s)]) r.cells.emplace_back(s / 4 % w_, s / 4 / w_), r.out = s % 4;
        std::ranges::reverse(r.cells);
        lay(edge, r);
        return r;
    }

private:
    int w_, h_;
    std::vector<Land> land_;
    std::vector<int> first_;               // the first edge over a cell
    std::vector<std::uint8_t> mask_, busy_;   // which ways lines leave it; 1: more than one goes there, 2: two cross, 3: one ends there
    std::vector<float> best_;
    std::vector<int> from_, seen_;
    int round_ = 0;

    /// What it costs to go through a cell, coming the way `d` and leaving the way `to`; nothing: it can't.
    [[nodiscard]] std::optional<float> pass(int edge, int x, int y, int d, int to, bool end) const {
        const auto i = at(x, y);
        if (land_[i] == wall) return std::nullopt;
        float c = upright(to) ? 2.0F : 1.0F;
        if (land_[i] != free) {   // a group's border is crossed straight
            if (d != to || upright(d) != (land_[i] == border_across)) return std::nullopt;
            c += end ? 9 : 1;
        }
        if (const int o = first_[i]; o >= 0) {
            if (together(edge, o) && busy_[i] < 2 + (end ? 2 : 0)) return says(edge) || says(o) ? c + 0.6F : c * 0.4F;
            const int straight = mask_[i];
            if (end || busy_[i] != 0 || d != to || straight != (upright(d) ? bit(left) | bit(right) : bit(up) | bit(down))) return std::nullopt;
            c += 7;
        }
        for (int k = 0; k < 4; ++k) if (land(x + kDx[k], y + kDy[k]) == wall) c += 0.5F;
        return c;
    }

    void lay(int edge, const Route& r) {
        for (std::size_t i = 0; i < r.cells.size(); ++i) {
            const auto [x, y] = r.cells[i];
            const auto toward = [&](std::size_t from, std::size_t to) {
                const int dx = r.cells[to].first - r.cells[from].first, dy = r.cells[to].second - r.cells[from].second;
                return dy < 0 ? up : dy > 0 ? down : dx < 0 ? left : right;
            };
            const int in_ = i == 0 ? r.out : toward(i - 1, i), out = i + 1 == r.cells.size() ? r.in : toward(i, i + 1);
            const int m = bit(back(in_)) | bit(out);
            const auto c = at(x, y);
            if (first_[c] < 0) first_[c] = edge, mask_[c] = static_cast<std::uint8_t>(m);
            else if (together(edge, first_[c])) mask_[c] |= static_cast<std::uint8_t>(m), busy_[c] = std::max<std::uint8_t>(busy_[c], 1);
            else busy_[c] = 2, mask_[c] = bit(up) | bit(down);   // the upright one goes over the other
            if (i + 1 == r.cells.size()) busy_[c] = 3;
        }
    }
};

[[nodiscard]] std::string_view line_glyph(int mask, Sketch::Pen pen) {
    constexpr std::array<std::string_view, 16> kThin{" ", "│", "│", "│", "─", "╯", "╮", "┤", "─", "╰", "╭", "├", "─", "┴", "┬", "┼"},
        kThick{" ", "┃", "┃", "┃", "━", "┛", "┓", "┫", "━", "┗", "┏", "┣", "━", "┻", "┳", "╋"};
    if (pen == Sketch::Pen::dotted && (mask == 3 || mask == 1 || mask == 2)) return "┆";
    if (pen == Sketch::Pen::dotted && (mask == 12 || mask == 4 || mask == 8)) return "┄";
    return (pen == Sketch::Pen::thick ? kThick : kThin)[static_cast<std::size_t>(mask)];
}

/// What stands at a line's end, going the way `d`; "": the line goes up to the box.
[[nodiscard]] std::string_view mark_glyph(Mark m, int d) {
    using G = std::array<std::string_view, 4>;
    constexpr G kArrow{"▲", "▼", "◀", "▶"}, kHollow{"△", "▽", "◁", "▷"};
    switch (m) {
        case Mark::arrow: case Mark::open: case Mark::half_top: case Mark::half_bottom: return kArrow[static_cast<std::size_t>(d)];
        case Mark::triangle: return kHollow[static_cast<std::size_t>(d)];
        case Mark::circle: case Mark::lollipop: return "○";
        case Mark::cross: return "×";
        case Mark::diamond: return "◇";
        case Mark::diamond_full: return "◆";
        default: return "";
    }
}

} // namespace

// ── boxes and lines ─────────────────────────────────────────────────────────

Letters letters_of(const Sketch& s, int most, const Wide& wide, double room, long& effort, int& lost) {
    using Shape = Sketch::Shape;
    const bool across = s.dir == Dir::left || s.dir == Dir::right;
    Graph g;
    g.dir = s.dir;
    g.node_gap = (across ? kY : 4 * kX) * room;
    g.rank_gap = (across ? 6 * kX : 2 * kY) * room;
    g.stem = across ? 2 * kX : kY;
    int ends = 0;
    for (const auto& e : s.edges) ends = std::max({ends, wide(e.at_from), wide(e.at_to)});
    if (ends > 0) g.rank_gap += across ? (ends + 2) * kX : 2 * kY;
    std::vector<int> degree(s.nodes.size(), 0);
    for (const auto& e : s.edges) {
        if (!e.from_group) ++degree[e.from];
        if (!e.to_group) ++degree[e.to];
    }
    for (int i = 0; i < len(s.nodes); ++i) {
        const auto& n = s.nodes[i];
        int w = 0;
        for (const auto& r : n.rows) w = std::max(w, wide(r.text));
        int h = len(n.rows);
        switch (n.shape) {
            case Shape::start: case Shape::stop: w = h = 1; break;
            case Shape::bar: w = across ? 1 : std::max(7, 3 * degree[i]), h = across ? std::max(3, 2 * degree[i] - 1) : 1; break;
            case Shape::bare: w += 2; break;
            case Shape::drum: w += 4, h += 3; break;
            case Shape::decision: w = std::max(1, w) + 4, h = std::max(1, h) + 2; break;
            default: w = std::max(1, w) + 4, h = std::max(1, h) + 2; break;
        }
        // (an odd width has a middle: lines into boxes of any width meet it)
        if (n.shape != Shape::start && n.shape != Shape::stop && !(across && n.shape == Shape::bar)) w |= 1;
        g.nodes.push_back({.w = w * kX, .h = h * kY, .group = n.group});
    }
    for (const auto& p : s.groups) g.groups.push_back({.parent = p.parent, .title_w = p.title.empty() ? 0 : (wide(p.title) + 6) * kX, .title_h = kY, .dir = p.dir, .pad = 2 * kX});
    for (const auto& e : s.edges) {
        LayEdge l{.from = e.from, .to = e.to, .from_group = e.from_group, .to_group = e.to_group, .length = e.length};
        if (!e.text.empty()) l.lw = (widest(e.text, wide) + 2) * kX, l.lh = len(e.text) * kY;
        g.edges.push_back(std::move(l));
    }
    lost = 0;
    if (!lay_out(g)) return {};

    // to whole cells, with room round everything for lines that go back
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
    const auto reach = [&](const Box& b) { x0 = std::min(x0, b.x), y0 = std::min(y0, b.y), x1 = std::max(x1, b.right()), y1 = std::max(y1, b.bottom()); };
    for (const auto& n : g.nodes) reach(n.box());
    for (const auto& p : g.groups) if (p.box.w > 0) reach(p.box);
    if (x1 < x0) return {};
    constexpr int kMargin = 5;
    if ((x1 - x0) / kX > most + 0.5) return {};
    const int w = static_cast<int>(std::ceil((x1 - x0) / kX)) + 2 * kMargin + 24, h = static_cast<int>(std::ceil((y1 - y0) / kY)) + 2 * kMargin + 1;
    if (static_cast<long>(w) * h > 400'000) return {};
    const auto col = [&](double x) { return static_cast<int>(std::lround((x - x0) / kX)) + kMargin; };
    const auto row = [&](double y) { return static_cast<int>(std::lround((y - y0) / kY)) + kMargin; };
    std::vector<Cells> at, parts;
    for (const auto& n : g.nodes) {
        const Box b = n.box();
        const int x = col(b.x), y = row(b.y);
        at.push_back({x, y, x + static_cast<int>(std::lround(b.w / kX)) - 1, y + static_cast<int>(std::lround(b.h / kY)) - 1});
    }
    // a group's border goes round what is in it as that was moved
    for (const auto& p : g.groups) parts.push_back({col(p.box.x), row(p.box.y), col(p.box.right()) - 1, row(p.box.bottom()) - 1});
    const auto hold = [&](int group, const Cells& b, int dx, int dy, int over) {
        if (group < 0) return;
        Cells& p = parts[group];
        p.x = std::min(p.x, b.x - dx), p.y = std::min(p.y, b.y - over), p.x1 = std::max(p.x1, b.x1 + dx), p.y1 = std::max(p.y1, b.y1 + dy);
    };
    for (int i = 0; i < len(at); ++i) hold(s.nodes[i].group, at[i], 2, 1, 2);
    for (int i = len(parts) - 1; i >= 0; --i) hold(s.groups[i].parent, parts[i], 2, 1, 2);

    Sheet sheet(w, h, wide);
    Roads roads(w, h);
    for (int i = 0; i < len(parts); ++i) {
        const Cells& p = parts[i];
        if (p.x1 <= p.x) continue;
        sheet.box(p, kRound, Tone::group);
        for (int x = p.x; x <= p.x1; ++x) roads.set(x, p.y, Roads::border_across), roads.set(x, p.y1, Roads::border_across);
        for (int y = p.y; y <= p.y1; ++y) roads.set(p.x, y, Roads::border_down), roads.set(p.x1, y, Roads::border_down);
        for (const int x : {p.x, p.x1}) for (const int y : {p.y, p.y1}) roads.set(x, y, Roads::wall);
        if (const auto& t = s.groups[i].title; !t.empty()) {
            sheet.put(p.x + 2, p.y, " " + t + " ", Tone::label);
            for (int k = 0; k < wide(t) + 2; ++k) roads.set(p.x + 2 + k, p.y, Roads::wall);
        }
    }
    for (int i = 0; i < len(at); ++i) {
        const auto& n = s.nodes[i];
        const Cells& b = at[i];
        for (int y = b.y; y <= b.y1; ++y) for (int x = b.x; x <= b.x1; ++x) roads.set(x, y, Roads::wall), sheet.put(x, y, " ", Tone::space);
        int y = b.y + 1;
        switch (n.shape) {
            case Shape::start: sheet.put(b.x, b.y, "●", Tone::box); continue;
            case Shape::stop: sheet.put(b.x, b.y, "◉", Tone::box); continue;
            case Shape::bar:
                for (int k = b.y; k <= b.y1; ++k) for (int x = b.x; x <= b.x1; ++x) sheet.put(x, k, across ? "┃" : "━", Tone::box);
                continue;
            case Shape::bare: --y; break;
            case Shape::round: sheet.box(b, kRound, Tone::box); break;
            case Shape::decision: sheet.box(b, kPointed, Tone::box); break;
            case Shape::twice: sheet.box(b, kTwice, Tone::box); break;
            case Shape::note: sheet.box(b, kSquare, Tone::group); break;
            case Shape::drum:
                sheet.box(b, kRound, Tone::box);
                for (int x = b.x + 1; x < b.x1; ++x) sheet.put(x, b.y + 1, "─", Tone::box);
                sheet.put(b.x, b.y + 1, "├", Tone::box), sheet.put(b.x1, b.y + 1, "┤", Tone::box);
                ++y;
                break;
            case Shape::box: sheet.box(b, kSquare, Tone::box); break;
        }
        for (const auto& r : n.rows) {
            if (r.rule) {
                for (int x = b.x + 1; x < b.x1; ++x) sheet.put(x, y, "─", Tone::box);
                sheet.put(b.x, y, "├", Tone::box), sheet.put(b.x1, y, "┤", Tone::box);
            } else if (r.left) sheet.put(b.x + 2, y, r.text, Tone::text);
            else sheet.centred(b.x + 1, b.x1 - 1, y, {r.text}, r.strong ? Tone::strong : Tone::text);
            ++y;
        }
    }

    // the lines: the short ones first, for the others can go round them
    const auto& es = s.edges;
    roads.together = [&](int a, int b) {
        const auto &p = es[a], &q = es[b];
        if (p.pen != q.pen || !p.at_from.empty() || !p.at_to.empty() || !q.at_from.empty() || !q.at_to.empty()) return false;
        return (p.from == q.from && p.from_group == q.from_group && p.a == q.a) || (p.to == q.to && p.to_group == q.to_group && p.b == q.b);
    };
    roads.says = [&](int i) { return !es[i].text.empty(); };
    const auto place = [&](int i, bool group) -> const Cells& { return group ? parts[i] : at[i]; };
    std::vector<int> order(es.size());
    std::iota(order.begin(), order.end(), 0);
    const auto far = [&](int i) {
        const Cells &a = place(es[i].from, es[i].from_group), &b = place(es[i].to, es[i].to_group);
        return std::abs(a.cx() - b.cx()) + 2 * std::abs(a.cy() - b.cy());
    };
    std::ranges::stable_sort(order, {}, far);
    std::vector<Route> routes(es.size());
    for (const int i : order) {
        const auto& e = es[i];
        if (e.pen == Sketch::Pen::hidden) continue;
        const bool self = e.from == e.to && e.from_group == e.to_group;
        if (auto r = roads.lead(i, place(e.from, e.from_group), place(e.to, e.to_group), s.dir, self, effort)) routes[i] = std::move(*r);
        else ++lost;
        if (effort < 0) return {};
    }
    for (int i = 0; i < len(es); ++i)
        for (const auto& [x, y] : routes[i].cells) sheet.put(x, y, line_glyph(roads.mask(x, y), es[roads.first(x, y)].pen), Tone::line);
    // the ends: a mark before the box, or the line joined to the box's border
    for (int i = 0; i < len(es); ++i) {
        const auto& r = routes[i];
        if (r.cells.empty()) continue;
        const auto end = [&](std::pair<int, int> c, int d, Mark m) {   // `d`: the way into the box
            const auto [x, y] = c;
            if (const auto glyph = mark_glyph(m, d); !glyph.empty()) return sheet.put(x, y, glyph, Tone::mark);
            const int bx = x + kDx[d], by = y + kDy[d];
            const std::string_view was = sheet.at(bx, by);
            if (was == (upright(d) ? "─" : "│")) sheet.put(bx, by, std::array<std::string_view, 4>{"┬", "┴", "├", "┤"}[static_cast<std::size_t>(d)], sheet.tone(bx, by));
        };
        end(r.cells.back(), r.in, es[i].b);
        if (r.cells.size() > 1 || es[i].b == Mark::none) end(r.cells.front(), back(r.out), es[i].a);
    }

    // the texts: on their own line, where nothing else is, near where the layout kept room for them
    std::vector<char> taken(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    const auto open = [&](int x, int y, int edge) {
        if (!roads.in(x, y) || taken[roads.at(x, y)] || roads.land(x, y) != Roads::free) return false;
        const int o = roads.first(x, y);
        return o < 0 || (o == edge && !roads.shared(x, y));
    };
    const auto put = [&](int x, int y, const std::vector<std::string>& text, int tw) {
        for (int k = 0; k < len(text); ++k) {
            for (int c = x; c < x + tw; ++c) if (roads.first(c, y + k) >= 0) sheet.put(c, y + k, " ", Tone::label);
            sheet.centred(x, x + tw - 1, y + k, {text[k]}, Tone::label);
            for (int c = x - 1; c <= x + tw; ++c) if (roads.in(c, y + k)) taken[roads.at(c, y + k)] = 1;
        }
    };
    for (int i = 0; i < len(es); ++i) {
        const auto& e = es[i];
        const auto& cells = routes[i].cells;
        if (cells.empty()) continue;
        if (!e.text.empty()) {
            const int tw = widest(e.text, wide), th = len(e.text), want_x = col(g.edges[i].label.x), want_y = row(g.edges[i].label.y);
            double least = 1e18;
            int bx = 0, by = 0;
            for (std::size_t k = 1; k + 1 < cells.size(); ++k) {
                const auto [cx, cy] = cells[k];
                const int m = roads.mask(cx, cy);
                const bool level = m == (bit(left) | bit(right)), tall = m == (bit(up) | bit(down));
                for (int how = 0; how < 3; ++how) {   // in the line; else beside it
                    const int x = how == 0 ? cx - tw / 2 : how == 1 ? cx + 2 : cx - 1 - tw, y = level && how > 0 ? cy - th : cy - (th - 1) / 2;
                    if (how > 0 && !tall && !level) continue;
                    if (level && how == 2) continue;
                    const int left_ = level && how == 1 ? cx - tw / 2 : x;
                    bool good = true;
                    for (int r = y; good && r < y + th; ++r) for (int c = left_ - 1; good && c <= left_ + tw; ++c) good = open(c, r, i);
                    if (!good) continue;
                    const double off = std::hypot(cx - want_x, 2.0 * (cy - want_y)) + std::abs(static_cast<double>(k) - static_cast<double>(cells.size()) / 2) * 0.2 + how * 3;
                    if (off < least) least = off, bx = left_, by = y;
                }
            }
            if (least < 1e18) put(bx, by, e.text, tw);
            else ++lost;
        }
        for (const bool start : {true, false}) {
            const std::string& t = start ? e.at_from : e.at_to;
            if (t.empty()) continue;
            const auto [cx, cy] = start ? cells.front() : cells.back();
            const int d = start ? routes[i].out : back(routes[i].in), tw = wide(t);
            const std::array<std::pair<int, int>, 4> spots = upright(d) ? std::array<std::pair<int, int>, 4>{{{cx + 1, cy}, {cx - tw, cy}, {cx + 1, cy + kDy[d]}, {cx - tw, cy + kDy[d]}}}
                : d == right ? std::array<std::pair<int, int>, 4>{{{cx, cy - 1}, {cx, cy + 1}, {cx + 1, cy - 1}, {cx + 1, cy + 1}}}
                             : std::array<std::pair<int, int>, 4>{{{cx - tw + 1, cy - 1}, {cx - tw + 1, cy + 1}, {cx - tw, cy - 1}, {cx - tw, cy + 1}}};
            bool done = false;
            for (const auto& [x, y] : spots) {
                bool good = true;
                for (int c = x; good && c < x + tw; ++c) good = open(c, y, i) && roads.first(c, y) < 0;
                if (!good) continue;
                sheet.put(x, y, t, Tone::label);
                for (int c = x; c < x + tw; ++c) taken[roads.at(c, y)] = 1;
                done = true;
                break;
            }
            if (!done) ++lost;
        }
    }
    Letters out = sheet.done();
    if (out.w > most) return {};
    return out;
}

} // namespace eemacs::core::diagram

namespace eemacs::core {

Letters diagram_letters(std::string_view source, int width, const std::function<int(std::string_view)>& cells) {
    using namespace diagram;
    Letters none;
    if (source.size() > 60'000 || width < 12) return none;
    const Wide wide = cells ? cells : Wide([](std::string_view s) { return static_cast<int>(std::ranges::count_if(s, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; })); });
    try {
        const Source s = read_source(source);
        const std::string kind = lower(s.kind);
        const auto ready = [&](Letters out, const Figure& f) {
            out.error = f.error;
            for (const Line& l : s.lines) if (Prelude p(s); p.takes(l) && !p.title.empty()) out.title = p.title;
            if (out.title.empty()) out.title = s.title;
            return out;
        };
        const auto style = [&](double cell) {
            FigureStyle st;
            st.px = 14;
            st.measure = [&wide, cell](std::string_view t, float, bool) { return static_cast<float>(wide(t) * cell); };
            return st;
        };
        // where it is too wide: its texts in shorter lines, and what goes across goes down
        if (kind == "sequencediagram") {
            for (const double cell : {8.0, 11.0, 15.0, 20.0}) {
                Talk t;
                const Figure f = draw_sequence(s, style(cell), &t);
                if (t.who.empty() || len(t.who) > 60) { none.error = f.error; return none; }
                if (Letters out = letters_of(t, width, wide); out.ok()) return ready(std::move(out), f);
            }
            return none;
        }
        if (kind == "pie" || kind == "gantt") {
            Bars b;
            const Figure f = (kind == "pie" ? draw_pie : draw_gantt)(s, style(8), &b);
            return ready(letters_of(b, width, wide), f);
        }
        if (kind == "mindmap") {
            std::vector<Twig> t;
            const Figure f = draw_mindmap(s, style(8), &t);
            return ready(letters_of(t, width, wide), f);
        }
        using Draw = Figure (*)(const Source&, const FigureStyle&, Sketch*);
        const Draw draw = kind.starts_with("flowchart") || kind == "graph" ? draw_flow : kind.starts_with("statediagram") ? draw_state
                          : kind.starts_with("classdiagram") ? draw_class : kind == "erdiagram" ? draw_er : Draw{};
        if (!draw) return none;
        Letters best;
        long effort = 3'000'000;   // (some 0.1 s: it is drawn again while somebody types in it)
        int least = std::numeric_limits<int>::max();
        for (const auto& [cell, turned] : {std::pair{8.0, false}, {12.0, false}, {8.0, true}, {12.0, true}, {18.0, false}, {18.0, true}}) {
            Sketch k;
            const Figure f = draw(s, style(cell), &k);
            if (k.nodes.empty() || len(k.nodes) > 150 || len(k.edges) > 250) { none.error = f.error; return none; }
            if (turned) {
                if (k.dir != Dir::left && k.dir != Dir::right) continue;
                k.dir = Dir::down;
            }
            for (const double room : {1.0, 1.7}) {
                int lost = 0;
                Letters out = letters_of(k, width, wide, room, effort, lost);
                if (!out.ok()) break;
                if (lost < least) least = lost, best = ready(std::move(out), f);
                if (least == 0) return best;
            }
            if (best.ok() && least < 2) break;
        }
        return best;
    } catch (...) { return none; }
}

} // namespace eemacs::core
