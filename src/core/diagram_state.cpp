// State diagrams: states and the ways between them, states made of others,
// forks and choices, and notes.

#include "diagram_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>

namespace eemacs::core::diagram {

namespace {

enum class Shape : std::uint8_t { state, start, stop, choice, bar, note };

struct State {
    std::string id, title;                 // title: "" when it is the id
    std::vector<std::string> says;         // its descriptions
    Shape shape = Shape::state;
    int group = -1;
    Label head, body;
    std::vector<Label> notes;
    std::vector<Beside> beside;
};
struct Way { int from = 0, to = 0; std::string text; bool note = false; };
struct Whole { std::string id; int parent = -1; std::optional<Dir> dir; bool region = false; };

struct Chart {
    Dir dir = Dir::down;
    std::vector<State> states;
    std::vector<Way> ways;
    std::vector<Whole> wholes;             // a state made of others; or a part of one that runs beside its other parts
    std::map<std::string, int, std::less<>> by_id;
    Styles styles;
    bool full = false;
};

class Reader {
public:
    Reader(const Source& s, const FigureStyle& st, Chart& c, Problem& p) : c_(c), p_(p), st_(st) {
        for (std::size_t i = 0; i < s.lines.size() && !c_.full; ++i) {
            if (const auto k = skip_description(s.lines, i); k > i) { i = k; continue; }
            const Line& l = s.lines[i];
            if (after_word(l.text, "note")) i = note(s.lines, i);
            else if (!line(l.text, 0)) p_.at(l);
        }
        for (const auto& [id, text, after, no] : notes_) hang(id, text, after, no);
    }

private:
    struct Open { int group; int outer; };     // the part things go in now, and the state it is a part of
    struct Hung { std::string id, text; bool after; int no; };
    Chart& c_;
    Problem& p_;
    const FigureStyle& st_;
    std::vector<Open> open_;
    std::vector<Hung> notes_;

    [[nodiscard]] int here() const { return open_.empty() ? -1 : open_.back().group; }

    int add(State s) {
        if (len(c_.states) >= kMostNodes) { c_.full = true; return 0; }
        c_.states.push_back(std::move(s));
        return len(c_.states) - 1;
    }

    int state(std::string_view raw) {
        const std::string id = c_.styles.take(raw);
        const auto [it, fresh] = c_.by_id.try_emplace(id, len(c_.states));
        if (fresh) return it->second = add({.id = id, .group = here()});
        // named outside before it was drawn inside
        if (State& s = c_.states[it->second]; s.group < 0) s.group = here();
        return it->second;
    }

    /// An end of a way: a state, or the dot where things start or stop.
    int end(std::string_view raw, bool from) {
        raw = trim(raw);
        if (!raw.starts_with("[*]")) return state(raw);
        const std::string id = std::string(from ? "[*]>" : "[*]<") + std::to_string(here());
        const auto [it, fresh] = c_.by_id.try_emplace(id, len(c_.states));
        if (fresh) it->second = add({.id = id, .shape = from ? Shape::start : Shape::stop, .group = here()});
        return it->second;
    }

    [[nodiscard]] int whole(std::string id, int parent, bool region) {
        if (len(c_.wholes) >= kMostGroups) { c_.full = true; return -1; }
        c_.wholes.push_back({.id = std::move(id), .parent = parent, .region = region});
        return len(c_.wholes) - 1;
    }

    /// "--": what came before and what comes now run beside each other.
    [[nodiscard]] bool divide() {
        if (open_.empty()) return false;
        Open& o = open_.back();
        if (o.group == o.outer) {
            const int first = whole("", o.outer, true);
            if (first < 0) return true;
            for (State& s : c_.states) if (s.group == o.outer) s.group = first;
            for (int i = 0; i < first; ++i) if (c_.wholes[i].parent == o.outer) c_.wholes[i].parent = first;
        }
        if (const int next = whole("", o.outer, true); next >= 0) o.group = next;
        return true;
    }

    /// The first ':' that is not of ":::".
    [[nodiscard]] static std::size_t colon(std::string_view s) noexcept {
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] != ':') continue;
            if (!s.substr(i).starts_with(":::")) return i;
            i += 2;
        }
        return std::string_view::npos;
    }

    [[nodiscard]] bool line(std::string_view s, int depth) {
        if (const auto at = s.find(" %%"); at != std::string_view::npos) s = s.substr(0, at);
        s = trim(s);
        while (s.ends_with(';')) s = trim(s.substr(0, s.size() - 1));
        if (s.empty() || c_.full) return true;
        if (s == "--" || (s.size() > 2 && s.find_first_not_of('-') == std::string_view::npos)) return divide();
        if (s.front() == '}') {
            if (open_.empty()) return false;
            open_.pop_back();
            return depth > 8 || line(s.substr(1), depth + 1);
        }
        const auto arrow = s.find("-->");
        if (arrow == std::string_view::npos) {
            if (const auto r = after_word(s, "direction")) {
                const auto d = direction(*r);
                if (!d) return false;
                (open_.empty() ? c_.dir : c_.wholes[here()].dir.emplace()) = *d;
                return true;
            }
            if (says_nothing(s) || c_.styles.read(s, true)) return true;
            if (const auto r = after_word(s, "state")) return declare(trim(*r), depth);
        }
        const auto say = colon(s);
        if (arrow == std::string_view::npos || say < arrow) {
            const auto id = trim(s.substr(0, say));
            if (id.empty() || id.find_first_of(" \t\"{}[]<>") != std::string_view::npos) return false;
            const int v = state(id);
            if (say != std::string_view::npos && !c_.full)
                if (const auto t = trim(s.substr(say + 1)); !t.empty()) c_.states[v].says.emplace_back(t);
            return true;
        }
        const auto from = trim(s.substr(0, arrow)), rest = trim(s.substr(arrow + 3));
        const auto cut = colon(rest);
        const auto to = trim(rest.substr(0, cut));
        if (from.empty() || to.empty()) return false;
        if (len(c_.ways) >= kMostEdges) { c_.full = true; return true; }
        const int a = end(from, true), b = end(to, false);
        c_.ways.push_back({a, b, cut == std::string_view::npos ? "" : std::string(trim(rest.substr(cut + 1)))});
        return true;
    }

    /// What follows "state".
    [[nodiscard]] bool declare(std::string_view r, int depth) {
        std::string title;
        if (r.starts_with('"')) {
            const auto e = r.find('"', 1);
            if (e == std::string_view::npos) return false;
            title = std::string(r.substr(1, e - 1));
            r = trim(r.substr(e + 1));
            const auto as = after_word(r, "as");
            if (as) r = trim(*as);
            else if (r.empty() || r.front() == '{') {   // state "Only a name" { ... }
                const int v = state(title);
                return r.empty() || opened(v, r, depth);
            } else return false;
        }
        const auto n = std::min(r.find_first_of(" \t{<["), r.size());
        auto id = r.substr(0, n);
        const auto rest = trim(r.substr(n));
        const auto say = colon(id);
        if (say != std::string_view::npos) id = id.substr(0, say);
        if (id.empty()) return false;
        const int v = state(id);
        if (c_.full) return true;
        if (!title.empty()) c_.states[v].title = title;
        if (rest.starts_with('{')) return opened(v, rest, depth);
        if (say != std::string_view::npos || rest.starts_with(':')) {
            if (const auto t = trim(r.substr(r.find(':', id.size()) + 1)); !t.empty()) c_.states[v].says.emplace_back(t);
            return true;
        }
        if (rest.starts_with("<<") || rest.starts_with("[[")) {
            const auto kind = lower(trim(rest.substr(2, rest.find_first_of(">]") == std::string_view::npos ? std::string_view::npos : rest.find_first_of(">]") - 2)));
            if (kind == "choice") c_.states[v].shape = Shape::choice;
            else if (kind == "fork" || kind == "join") c_.states[v].shape = Shape::bar;
            else return false;
            return true;
        }
        return rest.empty();
    }

    [[nodiscard]] bool opened(int v, std::string_view r, int depth) {
        if (c_.full) return true;
        if (len(open_) > 40) { c_.full = true; return true; }
        const int g = whole(c_.states[v].id, here(), false);
        if (g < 0) return true;
        open_.push_back({g, g});
        return depth > 8 || line(r.substr(1), depth + 1);
    }

    /// "note right of A : text", or the lines to "end note". Gives the last line it read.
    [[nodiscard]] std::size_t note(const std::vector<Line>& ls, std::size_t i) {
        auto r = trim(std::string_view(ls[i].text).substr(4));
        bool after = true;
        if (r.starts_with('"')) {   // on its own: note "text" as N1
            const auto e = r.find('"', 1);
            if (e == std::string_view::npos) { p_.at(ls[i]); return i; }
            const int v = add({.shape = Shape::note, .group = here()});
            if (!c_.full) c_.states[v].head = note_label(st_, r.substr(1, e - 1));
            return i;
        }
        if (const auto x = after_word(r, "right")) r = trim(*x);
        else if (const auto y = after_word(r, "left")) r = trim(*y), after = false;
        else {
            if (!line(ls[i].text, 0)) p_.at(ls[i]);
            return i;
        }
        if (const auto x = after_word(r, "of")) r = trim(*x);
        if (const auto at = colon(r); at != std::string_view::npos) {
            notes_.push_back({std::string(trim(r.substr(0, at))), std::string(trim(r.substr(at + 1))), after, ls[i].no});
            return i;
        }
        std::string text;
        for (std::size_t k = i + 1; k < ls.size(); ++k) {
            if (lower(ls[k].text) == "end note") {
                notes_.push_back({std::string(r), text, after, ls[i].no});
                return k;
            }
            if (!text.empty()) text += '\n';
            text += ls[k].text;
        }
        p_.at(ls[i]);   // not ended yet: the rest is not its text
        return i;
    }

    void hang(const std::string& id, const std::string& text, bool after, int no) {
        if (c_.full || id.empty()) return;
        const auto it = c_.by_id.find(id);
        if (it == c_.by_id.end()) { p_.at(no, "note of " + id); return; }
        const int v = it->second;
        Label l = note_label(st_, text);
        const bool made = std::ranges::any_of(c_.wholes, [&](const Whole& w) { return w.id == id && !w.region; });
        if (!made) {
            c_.states[v].beside.push_back(note_size(l, after));
            c_.states[v].notes.push_back(std::move(l));
            return;
        }
        // a state made of others has no side in the layout: its note is a box joined to it
        const int n = add({.shape = Shape::note, .group = c_.states[v].group, .head = std::move(l)});
        if (!c_.full) c_.ways.push_back({after ? v : n, after ? n : v, "", true});
    }
};

void measure(State& s, LayNode& v, const FigureStyle& st, const Css& css, bool across, int most_ways) {
    const double k = st.px / 14;
    v.beside = s.beside;
    const auto ring = [&](double d, int n) {
        v.w = v.h = d;
        for (int i = 0; i < n; ++i) v.outline.push_back({d / 2 * std::cos(2 * std::numbers::pi * i / n), d / 2 * std::sin(2 * std::numbers::pi * i / n)});
    };
    switch (s.shape) {
        case Shape::start: ring(15 * k, 24); return;
        case Shape::stop: ring(20 * k, 24); return;
        case Shape::choice: ring(30 * k, 4); return;
        case Shape::note: { const Beside b = note_size(s.head); v.w = b.w, v.h = b.h; return; }
        case Shape::bar: {
            const double l = std::max(76.0, 34.0 * most_ways) * k;
            v.w = across ? 7 * k : l, v.h = across ? l : 7 * k;
            return;
        }
        case Shape::state: break;
    }
    // a description stands in place of the name; more of them, below it
    std::size_t first = 0;
    std::string head = s.title;
    if (head.empty() && !s.says.empty()) head = s.says[0], first = 1;
    std::string body;
    for (std::size_t i = first; i < s.says.size(); ++i) body += (body.empty() ? "" : "\n") + s.says[i];
    s.body = label(st, body, st.px * 0.92, st.px * 18);
    s.head = label(st, head.empty() ? s.id : head, st.px, st.px * 15, css.bold || !s.body.empty());
    v.w = std::max({s.head.w + 32 * k, s.body.w + 26 * k, 48 * k});
    v.h = std::max(s.head.h, st.px * 1.4) + 18 * k + (s.body.empty() ? 0 : s.body.h + 12 * k);
}

void draw(Canvas& c, const State& s, const LayNode& n, const Css& css) {
    const double k = c.st.px / 14;
    const Box b = n.box();
    c.on(Canvas::nodes);
    const std::string solid = css.fill.empty() ? c.edge_ink : css.fill;
    switch (s.shape) {
        case Shape::start: c.circle(n.at, b.w / 2, {.fill = solid}); return;
        case Shape::stop: c.circle(n.at, b.w / 2 - 0.7, {.fill = c.st.ground, .stroke = solid, .width = 1.4}), c.circle(n.at, b.w / 2 - 4.5 * k, {.fill = solid}); return;
        case Shape::bar: c.rect(b, 3, {.fill = solid}); return;
        case Shape::note: draw_note(c, b, s.head); return;
        case Shape::choice:
        case Shape::state: break;
    }
    const BoxLook l = look_of(css, c.st);
    const Paint p{.fill = l.fill, .stroke = l.line, .width = l.width, .dash = l.dash};
    if (s.shape == Shape::choice) {
        c.poly({{b.cx(), b.y}, {b.right(), b.cy()}, {b.cx(), b.bottom()}, {b.x, b.cy()}}, p);
    } else {
        c.rect(b, 9 * k, p);
        if (s.body.empty()) c.text(n.at, s.head, l.ink, Anchor::middle, css.bold, css.italic);
        else {
            const double y = b.y + s.head.h + 12 * k;
            c.text({b.cx(), b.y + 7 * k + s.head.h / 2}, s.head, l.ink, Anchor::middle, true, css.italic);
            c.line({b.x, y}, {b.right(), y}, {.stroke = l.line, .width = 1});
            c.text({b.cx(), (y + b.bottom()) / 2}, s.body, mix(l.ink, l.fill == "none" ? c.st.ground : l.fill, 0.15), Anchor::middle, false, css.italic);
        }
    }
    draw_beside(c, n, s.notes);
}

} // namespace

Figure draw_state(const Source& s, const FigureStyle& st, Sketch* said) {
    Chart c;
    Problem problem;
    const Reader reader(s, st, c, problem);
    if (c.full) return failed("This diagram is too large to draw");
    if (c.states.empty()) return failed(problem.text.empty() ? "There is nothing in this diagram yet" : problem.text);

    Graph g;
    g.dir = c.dir;
    g.rank_gap = 46;
    // a part made late may hold a whole made early: the layout wants those that hold first
    std::vector<int> place(c.wholes.size(), -1), order;
    std::vector<std::vector<int>> in(c.wholes.size() + 1);
    for (int i = 0; i < len(c.wholes); ++i) in[static_cast<std::size_t>(c.wholes[i].parent) + 1].push_back(i);
    std::vector<int> todo(in[0].rbegin(), in[0].rend());
    while (!todo.empty()) {
        const int i = todo.back();
        todo.pop_back();
        place[i] = len(order);
        order.push_back(i);
        const auto& kids = in[static_cast<std::size_t>(i) + 1];
        todo.insert(todo.end(), kids.rbegin(), kids.rend());
    }
    std::map<std::string, int, std::less<>> made_of;
    std::vector<Label> titles;
    for (const int i : order) {
        const Whole& w = c.wholes[i];
        LayGroup lg{.parent = w.parent < 0 ? -1 : place[w.parent], .dir = w.dir};
        std::string title;
        if (w.region) {
            lg.pad = 12;
            if (!lg.dir) lg.dir = c.wholes[w.parent].dir;
        } else {
            made_of.try_emplace(w.id, len(g.groups));
            const State& v = c.states[c.by_id.find(w.id)->second];
            title = !v.title.empty() ? v.title : !v.says.empty() ? v.says[0] : v.id;
        }
        titles.push_back(group_title(st, title, lg));
        g.groups.push_back(lg);
    }

    std::vector<int> outs(c.states.size(), 0), ins(c.states.size(), 0), as_node(c.states.size(), -1), shown;
    for (const Way& w : c.ways) ++outs[w.from], ++ins[w.to];
    for (int i = 0; i < len(c.states); ++i) {
        State& v = c.states[i];
        if (v.shape == Shape::state && made_of.contains(v.id)) continue;
        Dir dir = c.dir;
        for (int w = v.group; w >= 0; w = c.wholes[w].parent) if (c.wholes[w].dir) { dir = *c.wholes[w].dir; break; }
        LayNode n;
        measure(v, n, st, c.styles.of(v.id), dir == Dir::left || dir == Dir::right, std::max(outs[i], ins[i]));
        n.group = v.group < 0 ? -1 : place[v.group];
        as_node[i] = len(g.nodes);
        shown.push_back(i);
        g.nodes.push_back(std::move(n));
    }
    std::vector<Label> tags;
    for (const Way& w : c.ways) {
        LayEdge e;
        e.from_group = as_node[w.from] < 0, e.to_group = as_node[w.to] < 0;
        e.from = e.from_group ? made_of.find(c.states[w.from].id)->second : as_node[w.from];
        e.to = e.to_group ? made_of.find(c.states[w.to].id)->second : as_node[w.to];
        tags.push_back(label(st, w.text, st.px * 0.88, st.px * 13));
        if (!tags.back().empty()) e.lw = tags.back().w + 8, e.lh = tags.back().h + 2;
        g.edges.push_back(std::move(e));
    }
    if (said) {
        said->take(g);
        for (int i = 0; i < len(c.ways); ++i) {
            Sketch::Edge& e = said->edges[i];
            e.text = Sketch::lines(tags[i]);
            if (c.ways[i].note) e.pen = Sketch::Pen::dotted;
            else e.b = Mark::arrow;
        }
        constexpr std::array<Sketch::Shape, 6> kShapes{Sketch::Shape::round, Sketch::Shape::start, Sketch::Shape::stop, Sketch::Shape::decision, Sketch::Shape::bar, Sketch::Shape::note};
        for (int i = 0; i < len(shown); ++i) {
            const State& v = c.states[shown[i]];
            Sketch::Node& n = said->nodes[i];
            n.shape = kShapes[static_cast<std::size_t>(v.shape)];
            n.rows = Sketch::rows(v.head, !v.body.empty());
            if (!v.body.empty()) {
                n.rows.push_back({.rule = true});
                for (auto& r : Sketch::rows(v.body)) n.rows.push_back(std::move(r));
            }
            for (const Label& note : v.notes) {
                said->nodes.push_back({Sketch::rows(note), Sketch::Shape::note, n.group});
                said->edges.push_back({.from = i, .to = len(said->nodes) - 1, .pen = Sketch::Pen::dotted});
            }
        }
        for (int i = 0; i < len(titles); ++i) for (const auto& l : Sketch::lines(titles[i])) said->groups[i].title += (said->groups[i].title.empty() ? "" : " ") + l;
        Figure f;
        f.error = problem.text;
        return f;
    }
    if (!lay_out(g)) return failed("This diagram is too large to draw");

    Canvas cv(st);
    for (int i = 0; i < len(g.groups); ++i) {
        const Whole& w = c.wholes[order[i]];
        Css css = w.region ? Css{} : c.styles.of(w.id, false);
        if (w.region) css.fill = "none", css.dash = "4 4";
        draw_group(cv, g, i, titles[i], css);
    }
    for (int i = 0; i < len(c.ways); ++i) {
        const LayEdge& e = g.edges[i];
        if (e.curve.empty()) continue;
        cv.on(Canvas::edges).edge(e.curve, c.ways[i].note ? note_line(cv) : Stroke{.colour = cv.edge_ink, .to = Mark::arrow});
        cv.on(Canvas::over).tag(e.label, tags[i]);
    }
    for (int i = 0; i < len(shown); ++i) draw(cv, c.states[shown[i]], g.nodes[i], c.styles.of(c.states[shown[i]].id));
    Figure f = cv.finish(s.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
