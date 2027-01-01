// eemacs::core — Mermaid's mindmap, timeline, journey and kanban: things that
// stand under each other by their indent or their section.
// (gitGraph has its own file, diagram_git.cpp.)

#include "diagram_kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace eemacs::core::diagram {

namespace {

constexpr double kPi = std::numbers::pi;

/// Lines whose text in quotes ("`...`" or @{ ... }) goes on below, made one. One that never ends stays as it is.
[[nodiscard]] std::vector<Line> joined(const std::vector<Line>& in) {
    std::vector<Line> out;
    for (std::size_t i = 0; i < in.size(); ++i) {
        out.push_back(in[i]);
        const std::string& t = in[i].text;
        std::string_view end;
        if (const auto q = t.find("\"`"); q != std::string::npos && t.find("`\"", q + 2) == std::string::npos) end = "`\"";
        else if (const auto m = t.find("@{"); m != std::string::npos && t.find('}', m) == std::string::npos) end = "}";
        if (end.empty()) continue;
        std::string all = t;
        for (std::size_t j = i + 1; j < in.size() && j < i + 30; ++j) {
            all += end == "}" ? ", " : "\n";
            all += in[j].text;
            if (in[j].text.find(end) == std::string::npos) continue;
            out.back().text = std::move(all);
            i = j;
            break;
        }
    }
    return out;
}

enum class Form : std::uint8_t { plain, rect, round, circle, bang, cloud, hexagon };
struct Named { std::string id, text, meta; Form form = Form::plain; };

/// `id[Text]`, `id((Text))`, `Text`, with `@{ ... }` after it.
[[nodiscard]] Named read_named(std::string_view s) {
    Named n;
    if (const auto at = s.find("@{"); at != std::string_view::npos) {
        const auto end = std::min(s.find('}', at), s.size());
        n.meta = std::string(s.substr(at + 2, end - at - 2));
        s = trim(s.substr(0, at));
    }
    struct Fence { std::string_view open, close; Form form; };
    constexpr std::array<Fence, 6> kFences{{{"((", "))", Form::circle}, {"))", "((", Form::bang}, {"{{", "}}", Form::hexagon}, {"[", "]", Form::rect}, {"(", ")", Form::round}, {")", "(", Form::cloud}}};
    const auto at = s.find_first_of("[({)");
    if (at != std::string_view::npos)
        for (const Fence& f : kFences) {
            const auto body = s.substr(at);
            if (!body.starts_with(f.open) || body.size() <= f.open.size()) continue;
            // text after the end is no part of it; without an end it is still being typed
            const auto close = body.rfind(f.close);
            const bool whole = close != std::string_view::npos && close >= f.open.size() && close + f.close.size() == body.size();
            if (!whole && f.form != Form::rect && f.form != Form::circle) continue;
            if (!whole && close != std::string_view::npos && close >= f.open.size()) continue;
            n.id = std::string(trim(s.substr(0, at)));
            n.text = unquote(body.substr(f.open.size(), whole ? close - f.open.size() : std::string_view::npos));
            n.form = f.form;
            return n;
        }
    n.id = std::string(s), n.text = unquote(s);
    return n;
}

} // namespace

// ── mindmap ─────────────────────────────────────────────────────────────────

namespace {

struct Leaf {
    std::string text;
    Form form = Form::plain;
    int parent = -1, depth = 0, branch = 0, indent = 0;
    std::vector<int> kids;
    Label label;
    double w = 0, h = 0, tall = 0;             // its size, and its subtree's height
    double lift = 0;                           // from its subtree's top to its centre
    int side = 1;                              // 1: right of the root
    Pt at;
    std::string hue;
};

/// A branch: a stroke that gets thinner on its way, smooth however steep it is.
void branch(Canvas& c, Pt a, Pt b, double w0, double w1, const std::string& colour, int steps) {
    const double mid = (a.x + b.x) / 2;
    std::vector<Pt> one, two;
    for (int i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps, u = 1 - t;
        const Pt p{u * u * u * a.x + 3 * u * t * mid + t * t * t * b.x, u * u * u * a.y + 3 * u * u * t * a.y + 3 * u * t * t * b.y + t * t * t * b.y};
        const double dx = 3 * u * u * (mid - a.x) + 3 * t * t * (b.x - mid), dy = 6 * u * t * (b.y - a.y), n = std::max(std::hypot(dx, dy), 1e-9);
        const double half = (w0 + (w1 - w0) * t) / 2;
        one.push_back({p.x - dy / n * half, p.y + dx / n * half});
        two.push_back({p.x + dy / n * half, p.y - dx / n * half});
    }
    one.insert(one.end(), two.rbegin(), two.rend());
    c.poly(one, {.fill = colour});
}

void draw_form(Canvas& c, Form form, const Box& b, const Paint& p, double k) {
    const Pt m{b.cx(), b.cy()};
    switch (form) {
        case Form::circle: c.circle(m, b.w / 2, p); break;
        case Form::hexagon: {
            const double e = std::min(b.h * 0.35, 16 * k);
            c.poly({{b.x + e, b.y}, {b.right() - e, b.y}, {b.right(), m.y}, {b.right() - e, b.bottom()}, {b.x + e, b.bottom()}, {b.x, m.y}}, p);
            break;
        }
        case Form::bang: {
            std::vector<Pt> pts;
            const int points = 18;
            for (int i = 0; i < 2 * points; ++i) {
                const double a = kPi * i / points, in = i % 2 == 0 ? 1 : 0.84;
                pts.push_back({m.x + b.w / 2 * in * std::cos(a), m.y + b.h / 2 * in * std::sin(a)});
            }
            c.poly(pts, p);
            break;
        }
        case Form::cloud: {
            Path d;
            constexpr int kPuffs = 9;
            const auto on = [&](int i) { const double a = 2 * kPi * i / kPuffs - kPi / 2; return Pt{m.x + (b.w / 2 - 6 * k) * std::cos(a), m.y + (b.h / 2 - 6 * k) * std::sin(a)}; };
            d.move(on(0));
            for (int i = 1; i <= kPuffs; ++i) {
                const Pt q = on(i - 1), r = on(i);
                const double s = std::hypot(q.x - r.x, q.y - r.y) * 0.56;
                d.arc(s, s, false, true, r);
            }
            c.path(d.close().d(), p, b);
            break;
        }
        case Form::rect: c.rect(b, 3 * k, p); break;
        case Form::round: case Form::plain: c.rect(b, 9 * k, p); break;
    }
}

} // namespace

Figure draw_mindmap(const Source& s, const FigureStyle& st, std::vector<Twig>* said) {
    std::vector<Leaf> v;
    Problem problem;
    Prelude pre(s);
    std::vector<int> up;                       // the way from the root to the last one
    for (const Line& l : joined(s.lines)) {
        if (l.text.starts_with("::") || pre.takes(l)) continue;   // icons and classes of a web page
        const Named n = read_named(l.text);
        if (len(v) >= kMostNodes) return failed(std::string(kTooLarge));
        Leaf leaf{.text = n.text, .form = n.form, .indent = l.indent};
        while (!up.empty() && v[up.back()].indent >= l.indent) up.pop_back();
        if (up.empty() && !v.empty()) problem.say("Line " + std::to_string(l.no) + " is a second root: a mindmap has one"), up.push_back(0);
        if (!up.empty()) {
            leaf.parent = up.back(), leaf.depth = v[leaf.parent].depth + 1;
            leaf.branch = leaf.depth == 1 ? len(v[0].kids) : v[leaf.parent].branch;
            v[leaf.parent].kids.push_back(len(v));
        }
        up.push_back(len(v));
        v.push_back(std::move(leaf));
    }
    if (v.empty()) return failed(std::string(kNothing));
    if (said) {
        for (const Leaf& n : v) said->push_back({plain(n.text), n.depth});
        Figure f;
        f.error = problem.text;
        return f;
    }

    const double px = st.px, k = px / 14;
    std::vector<std::string> hues;             // the root has the accent for itself
    for (const auto& t : st.tones) if (t != st.accent) hues.push_back(t);
    if (hues.empty()) hues.push_back(st.accent);
    for (Leaf& n : v) {
        const double size = n.depth == 0 ? px * 1.15 : n.depth == 1 ? px : px * 0.93;
        n.label = label(st, n.text, size, px * (n.depth == 0 ? 13 : 15), n.depth == 0);
        n.hue = hues[static_cast<std::size_t>(n.branch) % hues.size()];
        const double w = n.label.w, h = std::max(n.label.h, size * 1.4), pad = n.depth == 0 ? 1.4 : 1;
        n.w = w + 24 * k * pad, n.h = h + 13 * k * pad;
        switch (n.form) {
            case Form::plain: if (n.depth > 1) n.w = w + 10 * k, n.h = h + 5 * k; break;
            case Form::circle: n.w = n.h = std::hypot(w, h) + 16 * k * pad; break;
            case Form::hexagon: n.w += 14 * k; break;
            case Form::bang: n.w = w * 1.35 + 40 * k, n.h = h * 1.5 + 34 * k; break;
            case Form::cloud: n.w = w * 1.2 + 36 * k, n.h = h * 1.35 + 30 * k; break;
            case Form::rect: case Form::round: break;
        }
    }
    // the subtrees' heights, from the leaves up: a parent always stands before its children in the list
    const auto gap = [&](int depth) { return (depth <= 1 ? 18 : 8) * k; };
    const auto stack = [&](std::span<const int> kids, int depth) {
        double h = 0;
        for (const int i : kids) h += v[i].tall + (h > 0 ? gap(depth) : 0);
        return h;
    };
    for (int i = len(v) - 1; i > 0; --i) v[i].tall = std::max(v[i].h, stack(v[i].kids, v[i].depth + 1));
    // the root's children: the first ones right, the others left, about as high
    const std::span<const int> first(v[0].kids);
    std::size_t cut = first.size();
    double best = 1e300;
    for (std::size_t i = 1; first.size() > 1 && i <= first.size(); ++i)
        if (const double off = std::abs(stack(first.first(i), 1) - stack(first.subspan(i), 1)); off < best - 0.5) best = off, cut = i;
    v[0].at = {0, 0};
    const auto set = [&](std::span<const int> kids, double middle, int side) {
        double y = middle - stack(kids, v[kids[0]].depth) / 2;
        for (const int i : kids) {
            Leaf& n = v[i];
            const Leaf& p = v[n.parent];
            n.side = side;
            n.at = {p.at.x + side * (p.w / 2 + (n.depth == 1 ? 52 : 34) * k + n.w / 2), y + n.tall / 2};
            y += n.tall + gap(n.depth);
        }
    };
    if (cut > 0) set(first.first(cut), 0, 1);
    if (cut < first.size()) set(first.subspan(cut), 0, -1);
    for (int i = 1; i < len(v); ++i) if (!v[i].kids.empty()) set(v[i].kids, v[i].at.y, v[i].side);

    Canvas c(st);
    const int steps = len(v) > 300 ? 10 : 24;
    // a leaf without a shape stands on its branch, drawn on under it
    const auto bare = [&](const Leaf& n) { return n.form == Form::plain && n.depth > 1; };
    const auto foot = [&](const Leaf& n) { return bare(n) ? n.at.y + n.h / 2 : n.at.y; };
    const auto thick = [&](int depth) { return std::max(1.6, 7.5 - 2.4 * depth) * k; };
    for (const Leaf& n : v) {
        if (n.parent < 0) continue;
        const Leaf& p = v[n.parent];
        const std::string pen = mix(st.ground, n.hue, 0.8);
        // out of the root's middle, so that all of them leave it smoothly
        const Pt a{p.depth == 0 ? p.at.x + n.side * p.w * 0.25 : p.at.x + n.side * (p.w / 2 - (bare(p) ? 0 : 2 * k)), foot(p)}, b{n.at.x - n.side * (n.w / 2 - (bare(n) ? 0 : 1)), foot(n)};
        branch(c.on(Canvas::edges), a, b, thick(p.depth), thick(n.depth), pen, steps);
        if (bare(n)) c.line({n.at.x - n.w / 2, foot(n)}, {n.at.x + n.w / 2, foot(n)}, {.stroke = pen, .width = thick(n.depth)});
    }
    for (const Leaf& n : v) {
        const std::string fill = n.depth == 0 ? st.accent : tint(st, n.hue, n.depth == 1 ? 0.3 : 0.16);
        if (!bare(n)) draw_form(c.on(Canvas::nodes), n.form, round_pt(n.at, n.w, n.h), {.fill = fill, .stroke = n.depth == 0 ? mix(st.accent, st.ground, 0.25) : tint(st, n.hue, 0.8), .width = 1.3}, k);
        c.on(Canvas::over).text({n.at.x, n.at.y - (bare(n) ? 1 * k : 0)}, n.label, bare(n) ? st.ink : ink_on(fill, st));
    }
    Figure f = c.finish(pre.title, 14);
    f.error = problem.text;
    return f;
}

// ── timeline ────────────────────────────────────────────────────────────────

Figure draw_timeline(const Source& s, const FigureStyle& st) {
    struct Period { std::string name; std::vector<std::string> events; int section; Label label; std::vector<Label> cards; };
    std::vector<Period> v;
    std::vector<std::string> sections;
    Problem problem;
    Prelude pre(s);
    const bool down = s.head.starts_with("TD") || s.head.starts_with("TB");
    int count = 0;
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        if (const auto r = after_word(l.text, "section")) {
            if (len(sections) >= kMostGroups) return failed(std::string(kTooLarge));
            sections.push_back(std::string(*r));
            continue;
        }
        // a colon with a space after it starts an event; others belong to the text (10:30, https://)
        std::vector<std::string> parts(1);
        const std::string& t = l.text;
        const bool loose = t.find(": ") == std::string::npos && !t.ends_with(':');
        for (std::size_t i = 0; i < t.size(); ++i) {
            if (t[i] == ':' && (i + 1 == t.size() || t[i + 1] == ' ' || t[i + 1] == '\t' || (loose && parts.size() == 1))) parts.emplace_back();
            else parts.back() += t[i];
        }
        const std::string name(trim(parts[0]));
        if (name.empty() && v.empty()) { problem.at(l); continue; }
        if (!name.empty()) v.push_back({name, {}, len(sections) - 1, {}, {}});
        for (std::size_t i = 1; i < parts.size(); ++i)
            if (!trim(parts[i]).empty()) v.back().events.push_back(std::string(trim(parts[i]))), ++count;
        if (len(v) + count > kMostNodes) return failed(std::string(kTooLarge));
    }
    if (v.empty()) return failed(problem.text.empty() ? "This timeline has no periods yet" : problem.text);

    Canvas c(st);
    const double px = st.px, k = px / 14, gap = 14 * k;
    double w = 152 * k, head = 0;              // a column's width: more only for a word that is longer
    for (Period& p : v) {
        p.label = label(st, p.name, px, w - 22 * k, true);
        w = std::max(w, p.label.w + 22 * k), head = std::max(head, p.label.h + 14 * k);
        for (const auto& e : p.events) p.cards.push_back(label(st, e, px * 0.9, 130 * k)), w = std::max(w, p.cards.back().w + 22 * k);
    }
    const auto hue = [&](int i) { return tone(st, sections.empty() ? i : std::max(v[i].section, 0)); };
    const auto card = [&](const Box& b, const Label& l, const std::string& t) {
        const std::string fill = tint(st, t, 0.13);
        c.on(Canvas::nodes).rect(b, 6 * k, {.fill = fill, .stroke = tint(st, t, 0.4), .width = 1});
        c.on(Canvas::over).text({b.cx(), b.cy()}, l, ink_on(fill, st));
    };
    const auto period = [&](const Box& b, const Label& l, const std::string& t) {
        const std::string fill = mix(st.ground, t, 0.82);
        c.on(Canvas::nodes).rect(b, 7 * k, {.fill = fill});
        c.on(Canvas::over).text({b.cx(), b.cy()}, l, ink_on(fill, st));
    };
    const auto section = [&](const Box& b, const Label& l, const std::string& t) {
        const std::string fill = tint(st, t, 0.24);
        c.on(Canvas::nodes).rect(b, 7 * k, {.fill = fill});
        c.on(Canvas::over).text({b.cx(), b.cy()}, l, ink_on(fill, st));
    };
    const auto dot = [&](Pt at, const std::string& t) { c.on(Canvas::nodes).circle(at, 5.5 * k, {.fill = st.ground, .stroke = mix(st.ground, t, 0.85), .width = 2.6 * k}); };
    const auto axis = [&](Pt a, Pt b) { c.on(Canvas::groups).edge({a, {(a.x * 2 + b.x) / 3, (a.y * 2 + b.y) / 3}, {(a.x + b.x * 2) / 3, (a.y + b.y * 2) / 3}, b}, {.colour = c.edge_ink, .width = 2, .to = Mark::arrow}); };

    if (!down) {
        // the sections over their periods, the line of time, the events hanging from it
        std::vector<Label> names(v.size());
        double top = 0;
        const auto last_of = [&](int i) { int j = i; while (j + 1 < len(v) && v[j + 1].section == v[i].section) ++j; return j; };
        for (int i = 0; i < len(v) && !sections.empty(); i = last_of(i) + 1)
            if (v[i].section >= 0) names[i] = label(st, sections[v[i].section], px, (last_of(i) - i + 1) * (w + gap) - gap - 20 * k, true), top = std::max(top, names[i].h + 12 * k);
        const double y0 = top > 0 ? top + 10 * k : 0, line = y0 + head + 20 * k;
        for (int i = 0; i < len(v); ++i) {
            const double x = i * (w + gap);
            const std::string t = hue(i);
            if (!names[i].empty()) section({x, 0, (last_of(i) - i + 1) * (w + gap) - gap, top}, names[i], t);
            period({x, y0, w, head}, v[i].label, t);
            c.on(Canvas::edges).line({x + w / 2, y0 + head}, {x + w / 2, line}, {.stroke = tint(st, t, 0.7), .width = 1.6});
            dot({x + w / 2, line}, t);
            double y = line + 22 * k;
            for (int j = 0; j < len(v[i].cards); ++j) {
                const Label& l = v[i].cards[j];
                const Box b{x, y, w, l.h + 16 * k};
                c.on(Canvas::edges).line({x + w / 2, j == 0 ? line : y - 9 * k}, {x + w / 2, y}, {.stroke = tint(st, t, 0.6), .width = 1.4, .dash = "3 3"});
                card(b, l, t);
                y = b.bottom() + 9 * k;
            }
        }
        axis({-10 * k, line}, {len(v) * (w + gap) - gap + 24 * k, line});
    } else {
        double left = 0, y = 0;
        for (const Period& p : v) left = std::max(left, p.label.w + 24 * k);
        for (int i = 0; i < len(v); ++i) {
            const std::string t = hue(i);
            if (v[i].section >= 0 && (i == 0 || v[i].section != v[i - 1].section)) {
                const Label l = label(st, sections[v[i].section], px, left + 3 * w, true);
                if (i > 0) y += 8 * k;
                if (!l.empty()) section({-left - 22 * k, y, left + 22 * k + 24 * k + 3 * w + 2 * gap, l.h + 12 * k}, l, t), y += l.h + 26 * k;
            }
            // its events beside it, three in a row
            double h = v[i].label.h + 14 * k, low = 0;
            std::vector<double> rows;
            for (int j = 0; j < len(v[i].cards); j += 3) {
                double tall = 0;
                for (int m = j; m < std::min(j + 3, len(v[i].cards)); ++m) tall = std::max(tall, v[i].cards[m].h + 16 * k);
                rows.push_back(tall), low += tall + (j > 0 ? 9 * k : 0);
            }
            const double all = std::max(h, low), mid = y + (rows.empty() ? h : std::max(h, rows[0])) / 2;
            period({-left - 22 * k, mid - h / 2, left, h}, v[i].label, t);
            c.on(Canvas::edges).line({-22 * k, mid}, {rows.empty() ? 0 : 24 * k, mid}, {.stroke = tint(st, t, 0.7), .width = 1.6});
            dot({0, mid}, t);
            double at = mid - (rows.empty() ? 0 : rows[0]) / 2;
            for (int j = 0; j < len(v[i].cards); ++j) {
                if (j > 0 && j % 3 == 0) at += rows[static_cast<std::size_t>(j / 3 - 1)] + 9 * k;
                card({24 * k + (j % 3) * (w + gap), at, w, rows[static_cast<std::size_t>(j / 3)]}, v[i].cards[j], t);
            }
            y += all + 16 * k;
        }
        axis({0, -8 * k}, {0, y + 12 * k});
    }
    Figure f = c.finish(pre.title, 14);
    f.error = problem.text;
    return f;
}

// ── journey ─────────────────────────────────────────────────────────────────

Figure draw_journey(const Source& s, const FigureStyle& st) {
    struct Task { std::string name; double score; std::vector<int> who; int section; Label label; };
    std::vector<Task> v;
    std::vector<std::string> sections, people;
    Problem problem;
    Prelude pre(s);
    for (const Line& l : s.lines) {
        if (pre.takes(l)) continue;
        if (const auto r = after_word(l.text, "section")) {
            if (len(sections) >= kMostGroups) return failed(std::string(kTooLarge));
            sections.push_back(std::string(*r));
            continue;
        }
        const auto parts = split(l.text, ':');
        const auto score = parts.size() >= 2 ? number(parts[1]) : std::nullopt;
        if (!score || parts[0].empty()) { problem.at(l); continue; }
        Task t{parts[0], std::clamp(*score, 0.0, 5.0), {}, len(sections) - 1, {}};
        if (*score < 0 || *score > 5) problem.say("Line " + std::to_string(l.no) + ": a score goes from 1 to 5");
        if (parts.size() > 2)
            for (const auto& name : split(parts[2], ',')) {
                if (name.empty()) continue;
                auto it = std::ranges::find(people, name);
                if (it == people.end()) {
                    if (people.size() >= 60) continue;
                    people.push_back(name), it = people.end() - 1;
                }
                if (const int i = static_cast<int>(it - people.begin()); std::ranges::find(t.who, i) == t.who.end()) t.who.push_back(i);
            }
        if (len(v) >= kMostNodes) return failed(std::string(kTooLarge));
        v.push_back(std::move(t));
    }
    if (v.empty()) return failed(problem.text.empty() ? "This journey has no steps yet" : problem.text);

    Canvas c(st);
    const double px = st.px, k = px / 14, gap = 10 * k, small = px * 0.88;
    double w = 126 * k, card = 0;
    for (Task& t : v) {
        t.label = label(st, t.name, px * 0.93, 108 * k);
        w = std::max({w, t.label.w + 18 * k, len(t.who) * 13 * k + 20 * k});
        card = std::max(card, t.label.h + 16 * k + (people.empty() ? 0 : 15 * k));
    }
    const double wide = len(v) * (w + gap) - gap;
    // who takes part
    double y = 0;
    if (!people.empty()) {
        double x = 0;
        for (int i = 0; i < len(people); ++i) {
            const std::string name = fitted(st, plain(people[i]), small, px * 14);
            const double tw = text_width(st, name, small);
            if (x > 0 && x + tw + 16 * k > std::max(wide, 400 * k)) x = 0, y += 20 * k;
            c.on(Canvas::nodes).circle({x + 5 * k, y}, 5 * k, {.fill = tone(st, i + 3)});
            c.on(Canvas::over).text({x + 15 * k, y}, name, {st.dim, small, false, false, false, Anchor::start});
            x += tw + 34 * k;
        }
        y += 20 * k;
    }
    // sections over their steps
    const auto last_of = [&](int i) { int j = i; while (j + 1 < len(v) && v[j + 1].section == v[i].section) ++j; return j; };
    const auto hue = [&](int i) { return tone(st, std::max(v[i].section, 0)); };
    double band = 0;
    std::vector<Label> names(v.size());
    for (int i = 0; i < len(v); i = last_of(i) + 1)
        if (v[i].section >= 0) names[i] = label(st, sections[v[i].section], px, (last_of(i) - i + 1) * (w + gap) - gap - 16 * k, true), band = std::max(band, names[i].h + 12 * k);
    const double cards = y + (band > 0 ? band + 8 * k : 0), face = 13 * k, high = cards + card + 24 * k + face, step = 31 * k;
    const auto level = [&](double score) { return high + (5 - score) * step; };
    for (int i = 0; i <= 5; ++i) {
        if (i == 0 && std::ranges::none_of(v, [](const Task& t) { return t.score < 1; })) continue;
        c.on(Canvas::under).line({0, level(i)}, {wide, level(i)}, {.stroke = mix(st.ground, st.line, 0.3), .width = 1});
        c.on(Canvas::over).text({-10 * k, level(i)}, std::to_string(i), {st.dim, small, false, false, false, Anchor::end});
    }
    std::vector<Pt> way;
    for (int i = 0; i < len(v); ++i) {
        const Task& t = v[i];
        const double x = i * (w + gap), mid = x + w / 2;
        const std::string tint_of = hue(i), fill = tint(st, tint_of, 0.13);
        if (!names[i].empty()) {
            const Box b{x, y, (last_of(i) - i + 1) * (w + gap) - gap, band};
            const std::string f = mix(st.ground, tint_of, 0.82);
            c.on(Canvas::nodes).rect(b, 7 * k, {.fill = f});
            c.on(Canvas::over).text({b.cx(), b.cy()}, names[i], ink_on(f, st));
        }
        c.on(Canvas::nodes).rect({x, cards, w, card}, 7 * k, {.fill = fill, .stroke = tint(st, tint_of, 0.4), .width = 1});
        const double who = people.empty() ? 0 : 15 * k;
        c.on(Canvas::over).text({mid, cards + (card - who) / 2}, t.label, ink_on(fill, st));
        for (int j = 0; j < len(t.who); ++j) c.on(Canvas::nodes).circle({mid + (j - (len(t.who) - 1) / 2.0) * 13 * k, cards + card - 11 * k}, 4.5 * k, {.fill = tone(st, t.who[j] + 3)});
        // a face that says how it was
        const Pt at{mid, level(t.score)};
        c.on(Canvas::groups).line({mid, cards + card}, {mid, at.y - face}, {.stroke = tint(st, tint_of, 0.45), .width = 1.2, .dash = "3 3"});
        const std::string mood = t.score > 3 ? st.tones[1] : t.score >= 3 ? st.tones[2] : st.tones[3], skin = mix(st.ground, mood, 0.85), ink = ink_on(skin, st);
        c.on(Canvas::nodes).circle(at, face, {.fill = skin, .stroke = st.ground, .width = 2});
        c.circle({at.x - 4.4 * k, at.y - 3 * k}, 1.5 * k, {.fill = ink}), c.circle({at.x + 4.4 * k, at.y - 3 * k}, 1.5 * k, {.fill = ink});
        const double bend = std::clamp((t.score - 3) * 3.2, -6.0, 6.0) * k, my = at.y + 4.6 * k - bend * 0.3;
        Path mouth;
        mouth.move({at.x - 5 * k, my}).curve({at.x - 2.4 * k, my + bend}, {at.x + 2.4 * k, my + bend}, {at.x + 5 * k, my});
        c.path(mouth.d(), {.stroke = ink, .width = 1.6 * k}, round_pt(at, face, face));
        if (!way.empty()) {
            const Pt p = way.back();
            way.push_back({(p.x + at.x) / 2, p.y}), way.push_back({(p.x + at.x) / 2, at.y});
        }
        way.push_back(at);
    }
    c.on(Canvas::edges).edge(way, {.colour = c.edge_ink, .width = 2});
    Figure f = c.finish(pre.title, 14);
    f.error = problem.text;
    return f;
}

// ── kanban ──────────────────────────────────────────────────────────────────

Figure draw_kanban(const Source& s, const FigureStyle& st) {
    struct Card { Label text; std::string ticket, who, priority; double h = 0; };
    struct Column { Label title; std::vector<Card> cards; };
    std::vector<Column> v;
    Problem problem;
    Prelude pre(s);
    const double px = st.px, k = px / 14, small = px * 0.82, w = 216 * k;
    int base = -1, count = 0;
    for (const Line& l : joined(s.lines)) {
        if (l.text.starts_with("::") || pre.takes(l)) continue;
        const Named n = read_named(l.text);
        if (base < 0 || l.indent <= base) {    // as far left as the first one: a column
            if (len(v) >= kMostGroups) return failed(std::string(kTooLarge));
            base = l.indent;
            v.push_back({label(st, n.text, px, w - 60 * k, true), {}});
            continue;
        }
        if (++count > kMostNodes) return failed(std::string(kTooLarge));
        Card card{.text = label(st, n.text, px * 0.93, w - 44 * k)};
        for (const auto& pair : split(n.meta, ',')) {
            const auto colon = pair.find(':');
            if (colon == std::string::npos) { if (!pair.empty()) problem.at(l); continue; }
            const std::string key = lower(trim(std::string_view(pair).substr(0, colon))), value = unquote(std::string_view(pair).substr(colon + 1));
            if (key == "ticket") card.ticket = value;
            else if (key == "assigned") card.who = value;
            else if (key == "priority") card.priority = value;
            else if (key == "label" && !value.empty()) card.text = label(st, value, px * 0.93, w - 44 * k);
        }
        const bool foot = !card.ticket.empty() || !card.who.empty() || !card.priority.empty();
        card.h = card.text.h + 18 * k + (foot ? 23 * k : 0);
        v.back().cards.push_back(std::move(card));
    }
    if (v.empty()) return failed("This board has no columns yet");

    Canvas c(st);
    double title = 0, tall = 0, x = 0;
    for (const Column& col : v) title = std::max(title, col.title.h);
    for (const Column& col : v) {
        double h = 0;
        for (const Card& card : col.cards) h += card.h + 9 * k;
        tall = std::max(tall, h);
    }
    const double head = title + 24 * k, all = head + std::max(tall, 40 * k) + 3 * k;
    for (int i = 0; i < len(v); ++i) {
        // a word longer than a column stretches it
        double wide = std::max(w, v[i].title.w + 60 * k);
        for (const Card& card : v[i].cards) wide = std::max(wide, card.text.w + 44 * k);
        const std::string t = tone(st, i), ground = mix(st.ground, t, 0.09);
        c.on(Canvas::under).rect({x, 0, wide, all}, 10 * k, {.fill = ground, .stroke = tint(st, t, 0.28), .width = 1});
        const double cy = 4 * k + head / 2 - 2 * k;
        c.on(Canvas::nodes).circle({x + 18 * k, cy}, 4.5 * k, {.fill = t});
        c.on(Canvas::over).text({x + 31 * k, cy}, v[i].title, st.ink, Anchor::start);
        c.text({x + wide - 14 * k, cy}, std::to_string(v[i].cards.size()), {st.dim, small, false, false, false, Anchor::end});
        double y = head;
        for (const Card& card : v[i].cards) {
            const Box b{x + 9 * k, y, wide - 18 * k, card.h};
            const std::string fill = mix(st.ground, st.fill, 0.9);
            c.on(Canvas::nodes).rect(b, 7 * k, {.fill = fill, .stroke = mix(st.ground, st.line, 0.55), .width = 1});
            text_from(c.on(Canvas::over), b.x + 13 * k, b.y + 9 * k, card.text, ink_on(fill, st));
            const std::string p = lower(card.priority);
            const std::string mood = p == "very high" ? st.tones[3] : p == "high" ? st.tones[7] : p == "low" ? st.tones[0] : p == "very low" ? st.dim : st.tones[2];
            const double foot = b.bottom() - 15 * k;
            double at = b.x + 13 * k, end = b.right() - 11 * k;
            // who has it, on the right; then how much it matters, and its number
            if (!card.who.empty()) {
                const std::string who = fitted(st, plain(card.who), small, 80 * k);
                c.text({end, foot}, who, {st.dim, small, false, false, false, Anchor::end});
                end -= text_width(st, who, small) + 8 * k;
            }
            if (!card.priority.empty()) {
                c.on(Canvas::nodes).rect({b.x + 1 * k, b.y + 8 * k, 3 * k, b.h - 16 * k}, 1.5 * k, {.fill = mood});
                const std::string word = fitted(st, plain(card.priority), small, end - at - 14 * k);
                const double pill = text_width(st, word, small) + 12 * k;
                const std::string back = mix(fill, mood, 0.2);
                c.rect({at, foot - 8.5 * k, pill, 17 * k}, 8.5 * k, {.fill = back});
                c.on(Canvas::over).text({at + pill / 2, foot}, word, {readable(mood, back, st), small});
                at += pill + 8 * k;
            }
            if (!card.ticket.empty() && end - at > 24 * k) c.on(Canvas::over).text({at, foot}, fitted(st, plain(card.ticket), small, end - at), {readable(st.accent, fill, st), small, false, false, false, Anchor::start});
            y += card.h + 9 * k;
        }
        x += wide + 12 * k;
    }
    Figure f = c.finish(pre.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
