// Sequence diagrams in letters: a column for each of those who talk, a row or
// two for each thing said.

#include "diagram_letters.hpp"

#include <array>

namespace eemacs::core::diagram {

namespace {

struct Spot { Cells box; int y = 0, x0 = 0, x1 = 0; };   // where an act is drawn: its box or its rows, and a frame's sides

[[nodiscard]] std::string_view head_glyph(Mark m, bool to_right) {
    switch (m) {
        case Mark::none: return "";
        case Mark::cross: return "×";
        case Mark::circle: return "○";
        case Mark::open: return to_right ? ">" : "<";
        default: return to_right ? "▶" : "◀";
    }
}

class Stage {
public:
    Stage(const Talk& t, const Wide& wide) : t_(t), wide_(wide), n_(len(t.who)), x_(t.who.size()), born_(t.who.size(), 0), gone_(t.who.size(), -1) {}

    [[nodiscard]] Letters play(int most) {
        spread();
        down();
        int lo = x_[0] - head_w(0) / 2, hi = 0;
        for (int i = 0; i < n_; ++i) lo = std::min(lo, x_[i] - head_w(i) / 2), hi = std::max(hi, x_[i] + head_w(i) / 2);
        for (const Spot& s : spots_) if (s.x1 > s.x0) lo = std::min(lo, s.x0), hi = std::max(hi, s.x1);
        for (const auto& [a, b] : wings_) lo = std::min(lo, a), hi = std::max(hi, b);
        if (hi - lo + 1 > most || static_cast<long>(hi - lo + 1) * end_ > 400'000) return {};
        for (int& x : x_) x -= lo;
        for (Spot& s : spots_) s.x0 -= lo, s.x1 -= lo, s.box.x -= lo, s.box.x1 -= lo;
        for (auto& [a, b] : wings_) a -= lo, b -= lo;
        Sheet sheet(hi - lo + 1, end_ + 1, wide_);
        draw(sheet);
        return sheet.done();
    }

private:
    const Talk& t_;
    const Wide& wide_;
    int n_;
    std::vector<int> x_;                   // the lifelines
    std::vector<int> born_, gone_;         // the rows they go from and to
    std::vector<Spot> spots_;              // one for each act
    std::vector<std::pair<int, int>> wings_;   // the titles over the heads
    int end_ = 0, top_ = 0;

    [[nodiscard]] int head_w(int i) const { return std::max(3, widest(t_.who[i].name, wide_) + 4) | 1; }
    [[nodiscard]] int head_h(int i) const { return std::max(1, len(t_.who[i].name)) + 2; }

    void spread() {
        std::vector<int> gap(t_.who.size(), 0);
        struct Need { int a, b, w; };
        std::vector<Need> far;
        const auto need = [&](int a, int b, int w) {
            if (a > b) std::swap(a, b);
            if (a < 0 || b >= n_ || a == b) return;
            if (b == a + 1) gap[a] = std::max(gap[a], w);
            else far.push_back({a, b, w});
        };
        for (int i = 0; i + 1 < n_; ++i) need(i, i + 1, head_w(i) / 2 + head_w(i + 1) / 2 + (t_.who[i].group != t_.who[i + 1].group ? 5 : 3));
        for (const auto& g : t_.groups) if (g.first >= 0 && g.last > g.first) need(g.first, g.last, wide_(g.title) + 2 - head_w(g.first) / 2 - head_w(g.last) / 2);
        for (const auto& a : t_.acts) {
            const int w = widest(a.text, wide_);
            if (a.what == Talk::What::message) {
                if (a.a == a.b) need(a.a, a.a + 1, w + 7);
                else need(a.a, a.b, w + 4 + (a.creates >= 0 ? head_w(a.b) / 2 : 0));
            } else if (a.what == Talk::What::note) {
                if (a.side > 0) need(a.a, a.a + 1, w + 7);
                else if (a.side < 0) need(a.a - 1, a.a, w + 7);
                else if (a.a == a.b) need(a.a - 1, a.a, w / 2 + 4), need(a.a, a.a + 1, w / 2 + 4);
                else need(a.a, a.b, w - 2);
            }
        }
        std::ranges::stable_sort(far, {}, [](const Need& f) { return f.b - f.a; });
        for (const Need& f : far) {
            int have = 0;
            for (int i = f.a; i < f.b; ++i) have += gap[i];
            for (int i = f.a; have < f.w; ++have, i = i + 1 < f.b ? i + 1 : f.a) ++gap[i];
        }
        for (int i = 1; i < n_; ++i) x_[i] = x_[i - 1] + gap[i - 1];
    }

    /// The row of every act, and the sides of every frame.
    void down() {
        for (const auto& g : t_.groups) if (g.first >= 0) top_ = 1, wings_.emplace_back(x_[g.first] - head_w(g.first) / 2, x_[g.last] + head_w(g.last) / 2);
        int y = 0;
        for (int i = 0; i < n_; ++i) if (!t_.who[i].created) y = std::max(y, head_h(i));
        y += top_;
        for (int i = 0; i < n_; ++i) born_[i] = y;
        std::vector<int> open;                                  // the acts that opened the frames we are in
        std::vector<int> opened(t_.frames.size(), -1);
        const auto touch = [&](int a, int b) { if (!open.empty()) spots_[open.back()].x0 = std::min(spots_[open.back()].x0, a), spots_[open.back()].x1 = std::max(spots_[open.back()].x1, b); };
        for (int i = 0; i < len(t_.acts); ++i) {
            const auto& a = t_.acts[i];
            Spot s{.y = y};
            const int w = widest(a.text, wide_), h = len(a.text);
            switch (a.what) {
                case Talk::What::message:
                    if (a.a == a.b) {
                        y += std::max(2, h);
                        s.x0 = x_[a.a] - 1, s.x1 = x_[a.a] + 4 + w;
                        touch(s.x0 - 1, s.x1 + 1);
                        break;
                    }
                    y += h + 1;
                    touch(std::min(x_[a.a], x_[a.b]) - 2, std::max(x_[a.a], x_[a.b]) + 2);
                    if (a.creates >= 0) {   // the new one's head is where the arrow ends
                        const int hw = head_w(a.b), hh = head_h(a.b), above = hh / 2;
                        if (h < above) y += above - h;
                        s.box = {x_[a.b] - hw / 2, y - 1 - above, x_[a.b] - hw / 2 + hw - 1, y - 1 - above + hh - 1};
                        y = born_[a.b] = s.box.y1 + 1;
                        touch(s.box.x - 1, s.box.x1 + 1);
                    }
                    if (a.destroys >= 0) gone_[a.destroys] = y, y += 1;
                    break;
                case Talk::What::note: {
                    const int bw = w + 4, l = std::min(x_[a.a], x_[a.b]), r = std::max(x_[a.a], x_[a.b]);
                    int x = a.side > 0 ? l + 2 : a.side < 0 ? l - 1 - bw : (l + r) / 2 - bw / 2, x1 = x + bw - 1;
                    if (a.side == 0 && l != r) x = std::min(x, l - 2), x1 = std::max(x1, r + 2);
                    s.box = {x, y, x1, y + std::max(1, h) + 1};
                    s.x0 = x, s.x1 = x1;
                    y = s.box.y1 + 1;
                    touch(x - 1, x1 + 1);
                    break;
                }
                case Talk::What::open:
                    opened[a.a] = i;
                    open.push_back(i);
                    s.x0 = 1 << 20, s.x1 = -(1 << 20);
                    if (!t_.frames[a.a].empty()) y += std::max(1, h);
                    break;
                case Talk::What::part: y += std::max(1, h); break;
                case Talk::What::close: {
                    const int o = opened[a.a];
                    Spot& f = spots_[o];
                    if (f.x0 > f.x1) f.x0 = x_.front() - 2, f.x1 = x_.back() + 2;
                    int title = 0;
                    for (int k = o; k < i; ++k)
                        if ((t_.acts[k].what == Talk::What::open || t_.acts[k].what == Talk::What::part) && t_.acts[k].a == a.a)
                            title = std::max(title, widest(t_.acts[k].text, wide_) + (k == o ? wide_(t_.frames[a.a]) + 1 : 0));
                    const bool drawn = !t_.frames[a.a].empty();
                    if (drawn) f.x1 = std::max(f.x1, f.x0 + title + 6), y += 1;
                    f.box.y1 = y - 1;
                    open.pop_back();
                    touch(f.x0 - (drawn ? 2 : 0), f.x1 + (drawn ? 2 : 0));
                    break;
                }
                case Talk::What::on: case Talk::What::off: break;
            }
            spots_.push_back(s);
        }
        end_ = y + 1;
    }

    void head(Sheet& p, int i, int y) const {
        const Cells b{x_[i] - head_w(i) / 2, y, x_[i] - head_w(i) / 2 + head_w(i) - 1, y + head_h(i) - 1};
        for (int r = b.y; r <= b.y1; ++r) for (int c = b.x; c <= b.x1; ++c) p.put(c, r, " ", Tone::space);
        p.box(b, kRound, Tone::box);
        p.centred(b.x + 1, b.x1 - 1, b.y + 1, t_.who[i].name, Tone::strong);
        p.put(x_[i], b.y1, "┬", Tone::box);
    }

    void draw(Sheet& p) const {
        int low = 0;
        for (int i = 0; i < n_; ++i) if (!t_.who[i].created) low = std::max(low, head_h(i));
        for (std::size_t k = 0, w = 0; k < t_.groups.size(); ++k) {
            const auto& g = t_.groups[k];
            if (g.first < 0) continue;
            const auto [a, b] = wings_[w++];
            p.put(a, 0, "╭", Tone::group), p.put(b, 0, "╮", Tone::group);
            for (int x = a + 1; x < b; ++x) p.put(x, 0, "─", Tone::group);
            if (!g.title.empty() && b - a > 3) p.centred(a + 1, b - 1, 0, {" " + g.title + " "}, Tone::label);
        }
        // the lifelines; a heavy line while its owner is at work
        for (int i = 0; i < n_; ++i)
            for (int y = born_[i]; y < (gone_[i] >= 0 ? gone_[i] : end_ - 1); ++y) p.put(x_[i], y, "│", Tone::line);
        std::vector<std::vector<int>> busy(t_.who.size());
        int last = top_ + low;
        const auto stop = [&](int i, int y) {
            if (busy[i].empty()) return;
            for (int r = busy[i].back(); r <= y; ++r) p.put(x_[i], r, "┃", Tone::line);
            busy[i].pop_back();
        };
        for (int i = 0; i < len(t_.acts); ++i) {
            const auto& a = t_.acts[i];
            if (a.what == Talk::What::message) {
                last = spots_[i].y + (a.a == a.b ? 1 : len(a.text));
                if (a.on) busy[a.b].push_back(last);
                if (a.off) stop(a.a, last);
            }
            if (a.what == Talk::What::on) busy[a.a].push_back(last);
            if (a.what == Talk::What::off) stop(a.a, last);
        }
        for (int i = 0; i < n_; ++i) while (!busy[i].empty()) stop(i, (gone_[i] >= 0 ? gone_[i] : end_ - 1) - 1);

        for (int i = 0; i < len(t_.acts); ++i) {
            const auto& a = t_.acts[i];
            const Spot& s = spots_[i];
            if ((a.what != Talk::What::open && a.what != Talk::What::part) || t_.frames[a.a].empty()) continue;
            const auto o = std::ranges::find_if(t_.acts, [&](const Talk::Act& k) { return k.what == Talk::What::open && k.a == a.a; }) - t_.acts.begin();
            const Spot& f = spots_[static_cast<std::size_t>(o)];
            int x = f.x0 + 2;
            if (a.what == Talk::What::open) {
                p.box({f.x0, f.y, f.x1, f.box.y1}, kRound, Tone::group);
                p.put(x, s.y, " " + t_.frames[a.a] + " ", Tone::strong);
                x += wide_(t_.frames[a.a]) + 1;
            } else {
                for (int c = f.x0 + 1; c < f.x1; ++c) p.put(c, s.y, "╌", Tone::group);
                p.put(f.x0, s.y, "├", Tone::group), p.put(f.x1, s.y, "┤", Tone::group);
            }
            for (int k = 0; k < len(a.text); ++k) p.put(x, s.y + k, " " + a.text[k] + " ", Tone::label);
        }
        for (int i = 0; i < n_; ++i) if (!t_.who[i].created) head(p, i, top_ + low - head_h(i));
        for (int i = 0; i < len(t_.acts); ++i) {
            const auto& a = t_.acts[i];
            const Spot& s = spots_[i];
            if (a.what == Talk::What::note) {
                for (int r = s.box.y; r <= s.box.y1; ++r) for (int c = s.box.x; c <= s.box.x1; ++c) p.put(c, r, " ", Tone::group);
                p.box(s.box, kSquare, Tone::group);
                p.centred(s.box.x + 1, s.box.x1 - 1, s.box.y + 1, a.text, Tone::text);
            }
            if (a.what == Talk::What::message) a.a == a.b ? itself(p, a, s) : say(p, a, s);
            if (a.what == Talk::What::message && a.destroys >= 0) p.put(x_[a.destroys], gone_[a.destroys], "×", Tone::mark);
        }
    }

    [[nodiscard]] static std::string_view joint(std::string_view line, bool to_right) { return line == "┃" ? (to_right ? "┣" : "┫") : to_right ? "├" : "┤"; }

    void say(Sheet& p, const Talk::Act& a, const Spot& s) const {
        const bool on = x_[a.a] < x_[a.b];
        const int h = len(a.text), step = on ? 1 : -1;
        int y = s.y + h, end = x_[a.b] - step;
        if (a.creates >= 0) head(p, a.b, s.box.y), y = s.box.cy(), end = on ? s.box.x - 1 : s.box.x1 + 1;
        const int l = std::min(x_[a.a], end) + 1, r = std::max(x_[a.a], end) - (on ? 0 : 1);
        p.centred(l, r, y - h, a.text, Tone::text);
        const auto pass = [&](int c) { return std::ranges::any_of(x_, [&](int x) { return x == c; }); };
        for (int c = x_[a.a] + step; c != end + step; c += step) if (!pass(c)) p.put(c, y, a.dashed ? "╌" : "─", Tone::line);
        p.put(x_[a.a], y, joint(p.at(x_[a.a], y), on), Tone::line);
        if (const auto g = head_glyph(a.to, on); !g.empty()) p.put(end, y, g, Tone::mark);
        else if (a.creates < 0) p.put(x_[a.b], y, joint(p.at(x_[a.b], y), !on), Tone::line);
        if (const auto g = head_glyph(a.from, !on); !g.empty()) p.put(x_[a.a] + step, y, g, Tone::mark);
    }

    void itself(Sheet& p, const Talk::Act& a, const Spot& s) const {
        const int x = x_[a.a];
        const std::string_view line = a.dashed ? "╌" : "─";
        p.put(x, s.y, joint(p.at(x, s.y), true), Tone::line);
        p.put(x + 1, s.y, line, Tone::line), p.put(x + 2, s.y, line, Tone::line), p.put(x + 3, s.y, "╮", Tone::line);
        p.put(x + 2, s.y + 1, line, Tone::line), p.put(x + 3, s.y + 1, "╯", Tone::line);
        const auto g = head_glyph(a.to, false);
        p.put(x + 1, s.y + 1, g.empty() ? line : g, g.empty() ? Tone::line : Tone::mark);
        for (int k = 0; k < len(a.text); ++k) p.put(x + 5, s.y + k, a.text[k], Tone::text);
    }
};

} // namespace

Letters letters_of(const Talk& t, int most, const Wide& wide) { return Stage(t, wide).play(most); }

} // namespace eemacs::core::diagram
