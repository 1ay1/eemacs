// eemacs::core — Mermaid's sequence diagrams: read into a list of what happens,
// columns spread until every text has room, then drawn from top to bottom.

#include "diagram_kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace eemacs::core::diagram {

namespace {

enum class Role : std::uint8_t { box, actor, boundary, control, entity, database, collections, queue };

struct Actor {
    std::string id, text;
    Role role = Role::box;
    int group = -1;
    bool created = false, destroyed = false;   // by a message, not at the top or the bottom
    Label label;
    double w = 0, h = 0;                       // its head
    double reach = 0;                          // half of what it needs in its row
    double x = 0;                              // its lifeline
    double from = 0, to = 0;                   // where that starts and ends
    std::vector<std::pair<double, double>> holes;   // where a text stands on it
    std::vector<double> bars;                  // activations still open: where each began
};

using What = Talk::What;
struct Item {
    What what = What::message;
    int a = -1, b = -1;                        // whom it concerns; a frame's index in `a` for open, part and close
    std::string text;
    Mark from = Mark::none, to = Mark::none;
    bool dashed = false, on = false, off = false, dot_a = false, dot_b = false;
    int side = 0;                              // a note: left (-1), over (0), right (1)
    int creates = -1, destroys = -1;
    std::string number;
    Label label;
    double badge = 0;                          // the number's width
};

struct Frame {
    std::string kind;
    std::string fill;                          // a rect's: only a ground
    Line line;
    bool closed = false;
    double x0 = 1e9, x1 = -1e9, y0 = 0, y1 = 0, tab = 0;
    std::vector<double> parts;                 // the lines between its sections
};

struct Group { std::string text, fill; Label label; int first = -1, last = -1; };

struct Script {
    std::vector<Actor> actors;
    std::vector<Item> items;
    std::vector<Frame> frames;
    std::vector<Group> groups;
};

struct Arrow { std::string_view text; bool dashed; Mark from, to; };
constexpr std::array<Arrow, 18> kArrows{{
    {"<<-->>", true, Mark::arrow, Mark::arrow}, {"<<->>", false, Mark::arrow, Mark::arrow}, {"-->>", true, Mark::none, Mark::arrow}, {"->>", false, Mark::none, Mark::arrow},
    {"-->", true, Mark::none, Mark::none}, {"->", false, Mark::none, Mark::none},
    {"--x", true, Mark::none, Mark::cross}, {"-x", false, Mark::none, Mark::cross}, {"--)", true, Mark::none, Mark::open}, {"-)", false, Mark::none, Mark::open},
    {"--|\\", true, Mark::none, Mark::half_bottom}, {"-|\\", false, Mark::none, Mark::half_bottom}, {"--|/", true, Mark::none, Mark::half_top}, {"-|/", false, Mark::none, Mark::half_top},
    {"--\\\\", true, Mark::none, Mark::open}, {"-\\\\", false, Mark::none, Mark::open}, {"--//", true, Mark::none, Mark::open}, {"-//", false, Mark::none, Mark::open}}};

/// The first arrow in `s`. One with a head like `>` goes before `-x` and `-)`: "my-xbox->>B" is a name with a dash.
[[nodiscard]] const Arrow* find_arrow(std::string_view s, std::size_t& at) noexcept {
    for (const bool strong : {true, false})
        for (std::size_t i = 1; i < s.size(); ++i) {
            if (s[i] != '-' && s[i] != '<') continue;
            for (const Arrow& a : kArrows)
                if ((a.text.back() == '>') == strong && s.substr(i).starts_with(a.text)) { at = i; return &a; }
        }
    return nullptr;
}

/// A colour at the start of `s` ("rgba(1, 2, 3, 0.2) rest", "Aqua rest"), thinned to a ground; `s` moved past it.
[[nodiscard]] std::string take_colour(std::string_view& s, const FigureStyle& st) {
    s = trim(s);
    auto n = std::min(s.find_first_of(" \t("), s.size());
    if (n < s.size() && s[n] == '(') n = s.find(')') == std::string_view::npos ? n : s.find(')') + 1;
    const auto word = s.substr(0, n);
    if (lower(word) == "transparent") { s = trim(s.substr(n)); return st.ground; }
    if (!parse_colour(word)) return {};
    double alpha = 1;
    if (const auto parts = split(word.substr(0, word.size() - (word.ends_with(')') ? 1 : 0)), ','); parts.size() == 4) alpha = number(parts[3]).value_or(1);
    s = trim(s.substr(n));
    return backdrop(st, word, alpha);
}

class Reader {
public:
    Reader(const Source& s, const FigureStyle& st, Script& out, Problem& problem, Prelude& prelude) : st_(st), o_(out), problem_(problem) {
        for (const Line& l : s.lines) {
            if (prelude.takes(l)) continue;
            if (len(o_.actors) > 400 || len(o_.items) > kMostEdges || len(o_.frames) > kMostEdges) { full_ = true; return; }
            if (!read(l)) problem_.at(l);
        }
        for (const int f : open_) problem_.at(o_.frames[f].line.no, o_.frames[f].line.text + " (it has no end)");
        while (!open_.empty()) close();
        if (born_ >= 0) o_.actors[born_].created = false;   // no message has made it yet
    }
    [[nodiscard]] bool full() const noexcept { return full_; }

private:
    const FigureStyle& st_;
    Script& o_;
    Problem& problem_;
    std::map<std::string, int, std::less<>> named_;
    std::vector<int> open_;
    int group_ = -1, born_ = -1, dying_ = -1;
    bool counts_ = false, full_ = false;
    double count_ = 1, step_ = 1;

    int actor(std::string_view id) {
        const auto [it, fresh] = named_.try_emplace(std::string(id), len(o_.actors));
        if (fresh) o_.actors.push_back({.id = std::string(id), .text = std::string(id)});
        return it->second;
    }
    [[nodiscard]] int known(std::string_view id) const { const auto it = named_.find(id); return it == named_.end() ? -1 : it->second; }

    void close() {
        o_.frames[open_.back()].closed = true;
        o_.items.push_back({.what = What::close, .a = open_.back()});
        open_.pop_back();
    }

    /// "A@{ "type": "queue" } as Name"
    int declare(std::string_view s, Role role) {
        std::string text, id;
        if (const auto at = s.find("@{"); at != std::string_view::npos) {
            const auto end = std::min(s.find('}', at), s.size());
            for (const auto& pair : split(s.substr(at + 2, end - at - 2), ',')) {
                const auto colon = pair.find(':');
                if (colon == std::string::npos) continue;
                const std::string k = unquote(std::string_view(pair).substr(0, colon)), v = unquote(std::string_view(pair).substr(colon + 1));
                if (k == "alias") text = v;
                if (k != "type") continue;
                constexpr std::array<std::pair<std::string_view, Role>, 8> kRoles{{{"participant", Role::box}, {"actor", Role::actor}, {"boundary", Role::boundary},
                    {"control", Role::control}, {"entity", Role::entity}, {"database", Role::database}, {"collections", Role::collections}, {"queue", Role::queue}}};
                for (const auto& [name, r] : kRoles) if (name == v) role = r;
            }
            id = std::string(trim(s.substr(0, at)));
            s = trim(s.substr(std::min(end + 1, s.size())));
            if (const auto as = after_word(s, "as"); as && !as->empty()) text = std::string(*as);
        } else if (const auto as = s.find(" as "); as != std::string_view::npos) {
            id = std::string(trim(s.substr(0, as))), text = std::string(trim(s.substr(as + 4)));
        } else id = std::string(trim(s));
        if (id.empty()) return -1;
        const int i = actor(id);
        Actor& a = o_.actors[i];
        a.role = role;
        if (!text.empty()) a.text = text;
        if (group_ >= 0 && a.group < 0) a.group = group_;
        return i;
    }

    [[nodiscard]] bool read(const Line& l) {
        std::string_view s = l.text;
        while (s.ends_with(';') && s.find('#') == std::string_view::npos && s.find('&') == std::string_view::npos) s = trim(s.substr(0, s.size() - 1));
        const auto n = std::min(s.find_first_of(" \t:"), s.size());
        const std::string word = lower(s.substr(0, n));
        const auto rest = trim(s.substr(n));
        // a name may be a keyword too: "note->>B" is a message
        std::size_t at = 0;
        const bool spoken = find_arrow(s.substr(0, s.find(':')), at) != nullptr;
        if (word == "participant" || word == "actor") return declare(rest, word == "actor" ? Role::actor : Role::box) >= 0;
        if (word == "create") {
            for (const std::string_view w : {"participant", "actor"})
                if (const auto r = after_word(rest, w)) {
                    const int before = len(o_.actors), i = declare(*r, w == "actor" ? Role::actor : Role::box);
                    if (i < before) return false;   // it is there already
                    if (born_ >= 0) o_.actors[born_].created = false;
                    o_.actors[i].created = true, born_ = i;
                    return true;
                }
            return false;
        }
        if (word == "destroy") return (dying_ = known(rest)) >= 0;
        if (word == "box") {
            auto r = rest;
            std::string fill = take_colour(r, st_);
            if (len(o_.groups) >= kMostGroups) return false;
            o_.groups.push_back({std::string(r), fill.empty() ? tint(st_, st_.accent, 0.07) : fill, {}, -1, -1});
            group_ = len(o_.groups) - 1;
            return true;
        }
        if (word == "end" && !spoken) {
            if (group_ >= 0) { group_ = -1; return true; }
            if (open_.empty()) return false;
            close();
            return true;
        }
        if (!spoken)
            for (const std::string_view k : {"loop", "alt", "opt", "par", "par_over", "critical", "break", "rect"})
                if (word == k) {
                    Frame f{.kind = std::string(k == "par_over" ? "par" : k), .line = l};
                    auto r = rest;
                    if (k == "rect") {
                        f.fill = take_colour(r, st_);
                        if (f.fill.empty()) f.fill = tint(st_, st_.accent, 0.05);
                        r = {};
                    }
                    o_.items.push_back({.what = What::open, .a = len(o_.frames), .text = std::string(r)});
                    open_.push_back(len(o_.frames));
                    o_.frames.push_back(std::move(f));
                    return true;
                }
        if (!spoken && (word == "else" || word == "and" || word == "option")) {
            const std::string_view of = word == "else" ? "alt" : word == "and" ? "par" : "critical";
            if (open_.empty() || o_.frames[open_.back()].kind != of) return false;
            o_.items.push_back({.what = What::part, .a = open_.back(), .text = std::string(rest)});
            return true;
        }
        if (word == "autonumber") {
            counts_ = rest != "off";
            const auto parts = split(rest, ' ');
            if (const auto v = number(parts[0])) count_ = *v, step_ = 1;
            if (const auto v = number(parts.back()); v && parts.size() > 1) step_ = *v;
            return true;
        }
        if ((word == "activate" || word == "deactivate") && !spoken) {
            if (rest.empty()) return false;
            const int i = actor(rest);
            const bool on = word == "activate";
            // right after a message to it: that message starts it
            if (on && !o_.items.empty() && o_.items.back().what == What::message && o_.items.back().b == i && !o_.items.back().on) o_.items.back().on = true;
            else o_.items.push_back({.what = on ? What::on : What::off, .a = i});
            return true;
        }
        if (word == "note" && !spoken) return note(rest);
        if (!spoken && (word == "link" || word == "links" || word == "properties" || word == "details")) return true;   // menus of a web page
        return message(s);
    }

    [[nodiscard]] bool note(std::string_view s) {
        const auto colon = s.find(':');
        const std::string where = lower(s.substr(0, std::min(colon, s.size())));
        Item n{.what = What::note};
        std::size_t skip = 0;
        for (const auto& [w, side] : {std::pair<std::string_view, int>{"left of ", -1}, {"right of ", 1}, {"over ", 0}})
            if (where.starts_with(w)) skip = w.size(), n.side = side;
        if (skip == 0) return false;
        const auto who = split(s.substr(skip, std::min(colon, s.size()) - skip), ',');
        if (who[0].empty()) return false;
        n.a = n.b = actor(who[0]);
        if (who.size() > 1 && !who[1].empty() && n.side == 0) n.b = actor(who[1]);
        if (colon == std::string_view::npos) return false;
        n.text = said(s.substr(colon + 1));
        o_.items.push_back(std::move(n));
        return true;
    }

    [[nodiscard]] static std::string said(std::string_view s) {
        s = trim(s);
        for (const std::string_view w : {"wrap:", "nowrap:"})
            if (s.starts_with(w)) s = trim(s.substr(w.size()));
        return std::string(s);
    }

    [[nodiscard]] bool message(std::string_view s) {
        const auto colon = s.find(':');
        const auto head = s.substr(0, colon);
        std::size_t at = 0;
        const Arrow* arrow = find_arrow(head, at);
        if (!arrow) return false;
        auto from = trim(head.substr(0, at)), to = trim(head.substr(at + arrow->text.size()));
        Item m{.from = arrow->from, .to = arrow->to, .dashed = arrow->dashed};
        if (from.ends_with("()")) m.dot_a = true, from = trim(from.substr(0, from.size() - 2));
        if (to.starts_with('+')) m.on = true, to = trim(to.substr(1));
        else if (to.starts_with('-')) m.off = true, to = trim(to.substr(1));
        if (to.starts_with("()")) m.dot_b = true, to = trim(to.substr(2));
        if (from.empty() || to.empty()) return false;
        m.a = actor(from), m.b = actor(to);
        if (colon != std::string_view::npos) m.text = said(s.substr(colon + 1));
        if (born_ >= 0) {
            if (m.b == born_ && m.a != born_) m.creates = born_;
            else o_.actors[born_].created = false;
            born_ = -1;
        }
        if (dying_ >= 0 && (m.a == dying_ || m.b == dying_)) m.destroys = std::exchange(dying_, -1), o_.actors[m.destroys].destroyed = true;
        if (counts_) m.number = num(count_), count_ += step_;
        o_.items.push_back(std::move(m));
        return true;
    }
};

class Stage {
public:
    Stage(Script& s, const FigureStyle& st, Problem& problem) : s_(s), st_(st), problem_(problem), c_(st), k_(static_cast<double>(st.px) / 14) {}

    [[nodiscard]] Figure play(const std::string& title) {
        measure();
        spread();
        frame_widths();
        act();
        scenery();
        return c_.finish(title);
    }

private:
    Script& s_;
    const FigureStyle& st_;
    Problem& problem_;
    Canvas c_;
    double k_;
    double row_ = 0, box_h_ = 0;               // the heads' row, and the height the boxes in it share
    double y_ = 0;
    std::vector<int> inside_;                  // the frames open at this moment

    [[nodiscard]] double bar() const noexcept { return 5 * k_; }   // half an activation's width
    [[nodiscard]] double left(const Actor& a) const noexcept { return a.bars.empty() ? a.x : a.x - bar(); }
    [[nodiscard]] double right(const Actor& a) const noexcept { return a.bars.empty() ? a.x : a.x + bar() + std::min(len(a.bars) - 1, 5) * bar(); }

    // ── sizes ──────────────────────────────────────────────────────────────

    void measure() {
        const double px = st_.px;
        for (int i = 0; i < len(s_.actors); ++i) {
            Actor& a = s_.actors[i];
            a.label = label(st_, a.text, px, px * 14, a.role == Role::box);
            const bool inside = a.role == Role::box || a.role == Role::collections || a.role == Role::queue;
            a.w = inside ? std::max(a.label.w + 30 * k_, 84 * k_) : std::max(a.label.w + 6 * k_, 50 * k_);
            a.h = inside ? a.label.h + 18 * k_ : a.label.h + 48 * k_;
            if (a.role == Role::collections) a.h += 6 * k_, a.w += 6 * k_;
            if (inside) box_h_ = std::max(box_h_, a.h);
            if (a.group >= 0) {
                Group& g = s_.groups[a.group];
                g.first = g.first < 0 ? i : std::min(g.first, i), g.last = std::max(g.last, i);
            }
        }
        for (Actor& a : s_.actors) {
            if (a.role == Role::box || a.role == Role::collections || a.role == Role::queue) a.h = box_h_;
            if (!a.created) row_ = std::max(row_, a.h);
            a.reach = a.w / 2;
        }
        for (Group& g : s_.groups) {
            if (g.first < 0) continue;
            g.label = label(st_, g.text, px * 0.93, px * 16, true);
            if (g.first == g.last) s_.actors[g.first].reach = std::max(s_.actors[g.first].reach, g.label.w / 2);
        }
        for (Item& m : s_.items) {
            if (m.what == What::note) m.label = label(st_, m.text, px * 0.93, px * 16);
            if (m.what != What::message) continue;
            m.label = label(st_, m.text, px * 0.93, px * (18 + 9 * std::min(std::abs(m.a - m.b), 5)));
            if (!m.number.empty()) m.badge = std::max(17 * k_, text_width(st_, m.number, px * 0.75, true) + 9 * k_);
        }
    }

    /// The lifelines' places: each pair as far apart as what stands between them asks for.
    void spread() {
        const int n = len(s_.actors);
        std::vector<double> gap(n, 0);         // from i to i + 1
        double before = s_.actors[0].reach;    // room left of the first
        struct Need { int a, b; double w; };
        std::vector<Need> wide;
        const auto need = [&](int a, int b, double w) {
            if (a > b) std::swap(a, b);
            if (a < 0) before = std::max(before, w);
            else if (b >= n || a == b) return;
            else if (b == a + 1) gap[a] = std::max(gap[a], w);
            else wide.push_back({a, b, w});
        };
        for (int i = 0; i + 1 < n; ++i) {
            const Actor &a = s_.actors[i], &b = s_.actors[i + 1];
            const bool edge = a.group != b.group;
            need(i, i + 1, a.reach + b.reach + (edge ? 46 : 34) * k_);
        }
        for (const Group& g : s_.groups)
            if (g.first >= 0 && g.first != g.last) need(g.first, g.last, g.label.w - s_.actors[g.first].w / 2 - s_.actors[g.last].w / 2);
        for (const Item& m : s_.items) {
            if (m.what == What::message) {
                if (m.a == m.b) need(m.a, m.a + 1, self_width(m) + 22 * k_);
                else need(m.a, m.b, m.label.w + m.badge + 44 * k_ + (m.creates >= 0 ? s_.actors[m.b].w / 2 : 0));
            } else if (m.what == What::note) {
                const double w = m.label.w + 20 * k_;
                if (m.side > 0) need(m.a, m.a + 1, w + 30 * k_);
                else if (m.side < 0) need(m.a - 1, m.a, w + 30 * k_);
                else if (m.a == m.b) need(m.a - 1, m.a, w / 2 + 14 * k_), need(m.a, m.a + 1, w / 2 + 14 * k_);
                else need(m.a, m.b, w - 28 * k_);
            }
        }
        // what spans several columns widens them all alike, the nearest pairs first
        std::ranges::stable_sort(wide, {}, [](const Need& w) { return w.b - w.a; });
        for (const Need& w : wide) {
            double have = 0;
            for (int i = w.a; i < w.b; ++i) have += gap[i];
            if (have < w.w) for (int i = w.a; i < w.b; ++i) gap[i] += (w.w - have) / (w.b - w.a);
        }
        double x = before;
        for (int i = 0; i < n; ++i) s_.actors[i].x = std::round(x), x += gap[i];
    }

    [[nodiscard]] double self_width(const Item& m) const { return 34 * k_ + (m.label.empty() ? 0 : m.label.w + 8 * k_) + m.badge / 2 + bar(); }

    [[nodiscard]] Box note_box(const Item& n) const {
        const double w = n.label.w + 20 * k_, h = n.label.h + 12 * k_;
        const Actor &a = s_.actors[std::min(n.a, n.b)], &b = s_.actors[std::max(n.a, n.b)];
        if (n.side > 0) return {a.x + 16 * k_, 0, w, h};
        if (n.side < 0) return {a.x - 16 * k_ - w, 0, w, h};
        const double wide = n.a == n.b ? w : std::max(w, b.x - a.x + 28 * k_);
        return {(a.x + b.x) / 2 - wide / 2, 0, wide, h};
    }

    /// Each frame holds what happens in it, and its own title.
    void frame_widths() {
        const auto touch = [&](double lo, double hi) {
            if (inside_.empty()) return;
            Frame& f = s_.frames[inside_.back()];
            f.x0 = std::min(f.x0, lo), f.x1 = std::max(f.x1, hi);
        };
        for (Item& m : s_.items) {
            switch (m.what) {
                case What::message: {
                    const double a = s_.actors[m.a].x, b = s_.actors[m.b].x, r = 18 * k_;
                    touch(std::min(a, b) - r, std::max(a, b) + r);
                    if (m.a == m.b) touch(a - r, a + self_width(m) + 4 * k_);
                    if (m.creates >= 0) touch(b - s_.actors[m.b].w / 2, b + s_.actors[m.b].w / 2);
                    break;
                }
                case What::note: { const Box b = note_box(m); touch(b.x, b.right()); break; }
                case What::on: case What::off: touch(s_.actors[m.a].x - 18 * k_, s_.actors[m.a].x + 18 * k_); break;
                case What::open: inside_.push_back(m.a); break;
                case What::part: break;
                case What::close: {
                    Frame& f = s_.frames[m.a];
                    if (f.x0 > f.x1) f.x0 = s_.actors.front().x - 18 * k_, f.x1 = std::max(s_.actors.back().x + 18 * k_, f.x0 + 120 * k_);
                    if (f.fill.empty()) f.x0 -= 10 * k_, f.x1 += 10 * k_, f.tab = text_width(st_, f.kind, st_.px * 0.82, true) + 18 * k_;
                    inside_.pop_back();
                    touch(f.x0, f.x1);
                    break;
                }
            }
        }
        // titles are wrapped at the width their frame has; one that stays wider stretches it, and those round it
        std::vector<int> up;
        for (Item& m : s_.items) {
            if (m.what == What::open) up.push_back(m.a);
            if (m.what == What::open || m.what == What::part) {
                Frame& f = s_.frames[m.a];
                const double taken = (m.what == What::open ? f.tab : 0) + 22 * k_;
                m.label = label(st_, m.text, st_.px * 0.88, std::max(f.x1 - f.x0 - taken, 130 * k_));
                double want = f.x0 + taken + m.label.w;
                for (int i = len(up) - 1; i >= 0; --i, want += 10 * k_) s_.frames[up[i]].x1 = std::max(s_.frames[up[i]].x1, want);
            }
            if (m.what == What::close) up.pop_back();
        }
    }

    // ── from top to bottom ─────────────────────────────────────────────────

    /// A text goes here: the lifelines stop for it, and it stands on a patch where an activation is behind it.
    void clear(const Box& b) {
        const Box g = b.grown(2 * k_);
        bool patch = false;
        const auto from = std::ranges::lower_bound(s_.actors, g.x, {}, &Actor::x);
        for (auto a = from; a != s_.actors.end() && a->x < g.right(); ++a) {
            if (a->bars.empty()) a->holes.emplace_back(g.y, g.bottom());
            else patch = true;
        }
        if (!patch) return;
        std::string ground = st_.ground;
        for (const int f : inside_) if (!s_.frames[f].fill.empty()) ground = s_.frames[f].fill;
        c_.on(Canvas::nodes).rect(b.grown(1), 3, {.fill = ground});
    }

    void act() {
        double top = 0;
        for (const Group& g : s_.groups) if (g.first >= 0) top = std::max(top, g.label.empty() ? 8 * k_ : g.label.h + 14 * k_);
        group_top_ = -top;
        y_ = row_;
        for (Actor& a : s_.actors)
            if (!a.created) a.from = row_, head(a, row_ - a.h);
        y_ += 8 * k_;
        last_ = y_;
        for (Item& m : s_.items) {
            switch (m.what) {
                case What::message: m.a == m.b ? talk_to_self(m) : talk(m); break;
                case What::note: {
                    Box b = note_box(m);
                    b.y = y_ + 12 * k_;
                    const std::string& t = st_.tones[2];
                    c_.on(Canvas::nodes).rect(b, 4, {.fill = tint(st_, t, 0.16), .stroke = tint(st_, t, 0.5), .width = 1});
                    c_.on(Canvas::over).text({b.cx(), b.cy()}, m.label, st_.ink);
                    y_ = b.bottom() + 2 * k_;
                    last_ = y_;
                    break;
                }
                case What::open: open(m); break;
                case What::part: {
                    Frame& f = s_.frames[m.a];
                    y_ += 13 * k_;
                    f.parts.push_back(y_);
                    title(m, f.x0 + 12 * k_, y_ + 7 * k_);
                    y_ += (m.label.empty() ? 0 : m.label.h + 5 * k_);
                    break;
                }
                case What::close: {
                    y_ += 13 * k_;
                    s_.frames[m.a].y1 = y_;
                    inside_.pop_back();
                    y_ += 2 * k_;
                    break;
                }
                case What::on: s_.actors[m.a].bars.push_back(last_); break;
                case What::off: stop(s_.actors[m.a], last_); break;
            }
        }
        // the heads again at the bottom, when the ones at the top are far away
        y_ += 20 * k_;
        const double tall = y_ - row_;
        const bool mirror = tall > 300 * k_;
        double low = y_;
        for (Actor& a : s_.actors) {
            while (!a.bars.empty()) stop(a, y_ - 8 * k_);
            if (a.destroyed) continue;
            a.to = y_;
            if (mirror) head(a, y_), low = std::max(low, y_ + a.h);
        }
        bottom_ = low;
    }
    double last_ = 0, group_top_ = 0, bottom_ = 0;

    void stop(Actor& a, double y) {
        if (a.bars.empty()) return problem_.say(a.id + " is deactivated but was not active");
        const double from = a.bars.back(), x = a.x - bar() + std::min(len(a.bars) - 1, 5) * bar();
        a.bars.pop_back();
        bars_.push_back({len(a.bars), {x, from, 2 * bar(), std::max(y - from, 12 * k_)}});
    }
    struct Bar { int depth; Box box; };
    std::vector<Bar> bars_;

    void open(const Item& m) {
        Frame& f = s_.frames[m.a];
        y_ += 13 * k_;
        f.y0 = y_;
        inside_.push_back(m.a);
        if (!f.fill.empty()) { y_ += 2 * k_; return; }
        const double h = 20 * k_;
        const Box tab{f.x0, f.y0, f.tab, h};
        c_.on(Canvas::nodes);
        Path d;
        const double r = 6 * k_;
        d.move({tab.x, tab.bottom()}).to({tab.x, tab.y + r}).arc(r, r, false, true, {tab.x + r, tab.y}).to({tab.right(), tab.y}).to({tab.right(), tab.bottom() - r}).arc(r, r, false, true, {tab.right() - r, tab.bottom()}).close();
        const std::string fill = tint(st_, st_.accent, 0.24);
        tabs_.push_back({d.d(), fill, tab});
        c_.on(Canvas::over).text({tab.cx(), tab.cy()}, f.kind, {ink_on(fill, st_), st_.px * 0.82, true});
        title(m, f.x0 + f.tab + 9 * k_, f.y0 + std::max(0.0, (h - m.label.px * 1.4) / 2));
        y_ += std::max(h, m.label.h + 3 * k_);
    }
    struct Tab { std::string d, fill; Box box; };
    std::vector<Tab> tabs_;

    void title(const Item& m, double x, double top) {
        if (m.label.empty()) return;
        clear({x, top, m.label.w, m.label.h});
        text_from(c_.on(Canvas::over), x, top, m.label, mix(st_.dim, st_.ink, 0.3));
    }

    void badge(const Item& m, Pt at) {
        if (m.number.empty()) return;
        const double h = 17 * k_;
        c_.on(Canvas::nodes).rect(round_pt(at, m.badge, h), h / 2, {.fill = c_.edge_ink});
        c_.on(Canvas::over).text(at, m.number, {ink_on(c_.edge_ink, st_), st_.px * 0.75, true});
    }

    void dead(const Item& m, double y) {
        if (m.destroys < 0) return;
        Actor& a = s_.actors[m.destroys];
        while (!a.bars.empty()) stop(a, y);
        a.to = y;
        const double r = 7 * k_;
        const Paint p{.stroke = readable(st_.tones[3], st_.ground, st_), .width = 2};
        c_.on(Canvas::nodes).line({a.x - r, y - r}, {a.x + r, y + r}, p), c_.line({a.x - r, y + r}, {a.x + r, y - r}, p);
    }

    void talk(const Item& m) {
        Actor &a = s_.actors[m.a], &b = s_.actors[m.b];
        const double way = b.x > a.x ? 1 : -1;
        y_ += 12 * k_;
        double y = y_ + (m.label.empty() ? 10 * k_ : m.label.h + 5 * k_);
        if (m.creates >= 0) y = std::max(y, y_ + b.h / 2);   // the new head stands on the line
        const double x0 = way > 0 ? right(a) : left(a);
        if (m.on) b.bars.push_back(y);
        double x1 = way > 0 ? left(b) : right(b);
        Mark to = m.to;
        if (m.creates >= 0) x1 = b.x - way * b.w / 2, b.from = y + b.h / 2;
        else if (m.destroys == m.b) { x1 = b.x - way * 9 * k_; if (to == Mark::cross) to = Mark::none; }
        if (m.dot_b) x1 = b.x - way * 5 * k_;
        const Pt p{x0, y}, q{x1, y};
        c_.on(Canvas::nodes).edge({p, {p.x + (q.x - p.x) / 3, y}, {p.x + (q.x - p.x) * 2 / 3, y}, q}, {.colour = c_.edge_ink, .width = 1.4, .dash = m.dashed ? "4 4" : "", .from = m.from, .to = to});
        for (const auto& [dot, who] : {std::pair{m.dot_a, &a}, {m.dot_b, &b}})
            if (dot) c_.circle({who->x, y}, 4.5 * k_, {.fill = st_.ground, .stroke = c_.edge_ink, .width = 1.4});
        if (!m.label.empty()) {
            const double from = std::min(x0 + (way > 0 ? m.badge / 2 : 0), x1), till = std::max(x0 - (way < 0 ? m.badge / 2 : 0), x1), cy = y - 5 * k_ - m.label.h / 2;
            const Box text = round_pt({place_text(m, from, till), cy}, m.label.w, m.label.h);
            clear(text);
            c_.on(Canvas::over).text({text.cx(), cy}, m.label, st_.ink);
        }
        badge(m, p);
        if (m.creates >= 0) head(b, y - b.h / 2);
        y_ = y + (m.creates >= 0 ? b.h / 2 : 3 * k_);
        last_ = y;
        dead(m, y);
        if (m.off) stop(a, y);
    }

    /// The middle of the arrow, unless an activation of somebody in between is there: then beside it.
    [[nodiscard]] double place_text(const Item& m, double from, double till) const {
        const double mid = (from + till) / 2, half = m.label.w / 2 + 3 * k_;
        const int lo = std::min(m.a, m.b), hi = std::max(m.a, m.b);
        const auto blocked = [&](double x) {
            for (int i = lo + 1; i < hi; ++i)
                if (const Actor& o = s_.actors[i]; !o.bars.empty() && left(o) < x + half && right(o) > x - half) return true;
            return false;
        };
        if (!blocked(mid)) return mid;
        double best = mid, off = 1e18;
        for (int i = lo; i < hi; ++i) {
            const double a = i == lo ? from : right(s_.actors[i]), b = i + 1 == hi ? till : left(s_.actors[i + 1]);
            if (b - a < 2 * half) continue;
            const double x = std::clamp(mid, a + half, b - half);
            if (std::abs(x - mid) < off) off = std::abs(x - mid), best = x;
        }
        return best;
    }

    void talk_to_self(const Item& m) {
        Actor& a = s_.actors[m.a];
        const double h = std::max(20 * k_, m.label.h - 4 * k_), over = std::max(0.0, (m.label.h - h) / 2), y = y_ + 13 * k_ + over;
        const double x0 = right(a);
        if (m.on) a.bars.push_back(y + h);
        const double x1 = right(a), x = std::max(x0, x1) + 28 * k_ + m.badge / 2, r = 7 * k_;
        const auto flat = [](std::vector<Pt>& c, Pt to) { const Pt f = c.back(); c.push_back({f.x + (to.x - f.x) / 3, f.y + (to.y - f.y) / 3}), c.push_back({f.x + (to.x - f.x) * 2 / 3, f.y + (to.y - f.y) * 2 / 3}), c.push_back(to); };
        const auto turn = [](std::vector<Pt>& c, Pt corner, Pt to) { const Pt f = c.back(); c.push_back({(f.x + corner.x * 2) / 3, (f.y + corner.y * 2) / 3}), c.push_back({(to.x + corner.x * 2) / 3, (to.y + corner.y * 2) / 3}), c.push_back(to); };
        std::vector<Pt> path{{x0, y}};
        flat(path, {x - r, y}), turn(path, {x, y}, {x, y + r}), flat(path, {x, y + h - r}), turn(path, {x, y + h}, {x - r, y + h}), flat(path, {x1, y + h});
        c_.on(Canvas::nodes).edge(path, {.colour = c_.edge_ink, .width = 1.4, .dash = m.dashed ? "4 4" : "", .from = m.from, .to = m.to});
        if (!m.label.empty()) {
            const double tx = x + 8 * k_, top = y + h / 2 - m.label.h / 2;
            clear({tx, top, m.label.w, m.label.h});
            text_from(c_.on(Canvas::over), tx, top, m.label, st_.ink);
        }
        badge(m, {x0, y});
        y_ = y + h + over + 2 * k_;
        last_ = y + h;
        dead(m, y + h);
        if (m.off) stop(a, y + h);
    }

    // ── who ────────────────────────────────────────────────────────────────

    void head(const Actor& a, double top) {
        const Paint p{.fill = st_.fill, .stroke = st_.line, .width = 1.2}, pen{.stroke = c_.edge_ink, .width = 1.6};
        const Box b{a.x - a.w / 2, top, a.w, a.h};
        const double k = k_, x = a.x;
        c_.on(Canvas::nodes);
        Pt text{x, b.cy()};
        const auto under = [&] { text.y = top + 46 * k + a.label.h / 2; };
        switch (a.role) {
            case Role::box: c_.rect(b, 7 * k, p); break;
            case Role::collections:
                c_.rect({b.x + 6 * k, b.y, b.w - 6 * k, b.h - 6 * k}, 5 * k, p);
                c_.rect({b.x, b.y + 6 * k, b.w - 6 * k, b.h - 6 * k}, 5 * k, p);
                text = {x - 3 * k, b.cy() + 3 * k};
                break;
            case Role::queue: {
                const double rx = 8 * k;
                Path d, lid;
                d.move({b.right() - rx, b.y}).arc(rx, b.h / 2, false, true, {b.right() - rx, b.bottom()}).to({b.x + rx, b.bottom()}).arc(rx, b.h / 2, false, true, {b.x + rx, b.y}).close();
                lid.move({b.right() - rx, b.y}).arc(rx, b.h / 2, false, false, {b.right() - rx, b.bottom()});
                c_.path(d.d(), p, b), c_.path(lid.d(), {.stroke = p.stroke, .width = p.width}, b);
                text.x -= rx / 2;
                break;
            }
            case Role::actor:
                c_.circle({x, top + 9 * k}, 7 * k, {.fill = st_.fill, .stroke = pen.stroke, .width = pen.width});
                c_.line({x, top + 16 * k}, {x, top + 29 * k}, pen);
                c_.line({x - 11 * k, top + 21 * k}, {x + 11 * k, top + 21 * k}, pen);
                c_.poly({{x - 9 * k, top + 41 * k}, {x, top + 29 * k}, {x + 9 * k, top + 41 * k}}, pen, false);
                under();
                break;
            case Role::boundary: case Role::control: case Role::entity: {
                const Pt m{x + (a.role == Role::boundary ? 6 * k : 0), top + 22 * k};
                const double r = 15 * k;
                c_.circle(m, r, {.fill = st_.fill, .stroke = pen.stroke, .width = pen.width});
                if (a.role == Role::boundary) c_.line({m.x - r - 12 * k, m.y}, {m.x - r, m.y}, pen), c_.line({m.x - r - 12 * k, m.y - 11 * k}, {m.x - r - 12 * k, m.y + 11 * k}, pen);
                if (a.role == Role::control) c_.poly({{m.x + 5 * k, m.y - r - 5 * k}, {m.x - 1 * k, m.y - r}, {m.x + 5 * k, m.y - r + 5 * k}}, pen, false);
                if (a.role == Role::entity) c_.line({m.x - r, m.y + r + 3 * k}, {m.x + r, m.y + r + 3 * k}, pen);
                under();
                break;
            }
            case Role::database: {
                const Box d{x - 16 * k, top + 4 * k, 32 * k, 36 * k};
                const double ry = 5 * k;
                Path side, lid;
                side.move({d.x, d.y + ry}).arc(d.w / 2, ry, false, true, {d.right(), d.y + ry}).to({d.right(), d.bottom() - ry}).arc(d.w / 2, ry, false, true, {d.x, d.bottom() - ry}).close();
                lid.move({d.x, d.y + ry}).arc(d.w / 2, ry, false, false, {d.right(), d.y + ry});
                c_.path(side.d(), {.fill = st_.fill, .stroke = pen.stroke, .width = pen.width}, d), c_.path(lid.d(), pen, d);
                under();
                break;
            }
        }
        c_.on(Canvas::over).text(text, a.label, a.role == Role::box || a.role == Role::queue || a.role == Role::collections ? ink_on(st_.fill, st_) : st_.ink);
    }

    /// What is behind the actors: groups, grounds, lifelines, frames, activations.
    void scenery() {
        c_.on(Canvas::under);
        for (const Group& g : s_.groups) {
            if (g.first < 0) continue;
            double x0 = 1e18, x1 = -1e18;
            for (int i = g.first; i <= g.last; ++i)
                if (s_.actors[i].group >= 0 && &s_.groups[s_.actors[i].group] == &g) x0 = std::min(x0, s_.actors[i].x - s_.actors[i].reach), x1 = std::max(x1, s_.actors[i].x + s_.actors[i].reach);
            const Box b{x0 - 10 * k_, group_top_, x1 - x0 + 20 * k_, bottom_ + 10 * k_ - group_top_};
            c_.on(Canvas::under).rect(b, 9 * k_, {.fill = g.fill, .stroke = c_.group_line, .width = 1});
            c_.on(Canvas::over).text({b.cx(), group_top_ + 7 * k_ + g.label.h / 2}, g.label, mix(st_.dim, st_.ink, 0.35));
        }
        c_.on(Canvas::under);
        for (const Frame& f : s_.frames) {
            const Box b{f.x0, f.y0, f.x1 - f.x0, f.y1 - f.y0};
            if (!f.fill.empty()) c_.rect(b, 7 * k_, {.fill = f.fill});
            else c_.rect(b, 6 * k_, {.fill = st_.accent, .opacity = 0.03});
        }
        c_.on(Canvas::groups);
        const Paint life{.stroke = mix(st_.ground, st_.line, 0.75), .width = 1.2};
        for (Actor& a : s_.actors) {
            std::ranges::sort(a.holes);
            double y = a.from;
            for (const auto& [from, to] : a.holes) {
                if (from > y && from < a.to) c_.line({a.x, y}, {a.x, from}, life);
                y = std::max(y, to);
            }
            if (y < a.to) c_.line({a.x, y}, {a.x, a.to}, life);
        }
        const std::string rim = mix(st_.ground, st_.accent, 0.42);
        for (const Frame& f : s_.frames) {
            if (!f.fill.empty()) continue;
            c_.rect({f.x0, f.y0, f.x1 - f.x0, f.y1 - f.y0}, 6 * k_, {.stroke = rim, .width = 1.1});
            for (const double y : f.parts) c_.line({f.x0, y}, {f.x1, y}, {.stroke = rim, .width = 1.1, .dash = "5 4"});
        }
        c_.on(Canvas::edges);
        std::ranges::stable_sort(bars_, {}, &Bar::depth);
        for (const Bar& b : bars_) c_.rect(b.box, 2.5 * k_, {.fill = tint(st_, st_.accent, 0.3), .stroke = tint(st_, st_.accent, 0.65), .width = 1});
        for (const Tab& t : tabs_) c_.path(t.d, {.fill = t.fill, .stroke = rim, .width = 1.1}, t.box);
    }
};

} // namespace

Figure draw_sequence(const Source& s, const FigureStyle& st, Talk* said) {
    Script script;
    Problem problem;
    Prelude prelude(s);
    const Reader reader(s, st, script, problem, prelude);
    if (reader.full()) return failed(std::string(kTooLarge));
    if (script.actors.empty()) return failed(problem.text.empty() ? std::string(kNothing) : problem.text);
    if (said) {
        const double px = st.px;
        for (const Actor& a : script.actors) said->who.push_back({Sketch::lines(label(st, a.text, px, px * 14)), a.group, a.created});
        for (const Group& g : script.groups) said->groups.push_back({plain(g.text)});
        for (int i = 0; i < len(script.actors); ++i)
            if (const int g = script.actors[i].group; g >= 0) {
                if (said->groups[g].first < 0) said->groups[g].first = i;
                said->groups[g].last = i;
            }
        for (const Frame& f : script.frames) said->frames.push_back(f.kind == "rect" ? "" : f.kind);
        for (const Item& m : script.items) {
            const double most = m.what == What::note ? 16 : 18 + 9 * std::min(std::abs(m.a - m.b), 5);
            said->acts.push_back({.what = m.what, .a = m.a, .b = m.b, .text = Sketch::lines(label(st, (m.number.empty() ? "" : m.number + ". ") + m.text, px, px * most)),
                                  .from = m.dot_a ? Mark::circle : m.from, .to = m.dot_b ? Mark::circle : m.to, .dashed = m.dashed, .on = m.on, .off = m.off,
                                  .side = m.side, .creates = m.creates, .destroys = m.destroys});
        }
        Figure f;
        f.error = problem.text;
        return f;
    }
    Figure f = Stage(script, st, problem).play(prelude.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
