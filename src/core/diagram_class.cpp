// Class diagrams: boxes of members, the relations between them with what
// stands at their ends, namespaces, and notes.

#include "diagram_detail.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace eemacs::core::diagram {

// ── what stands at a line's ends ────────────────────────────────────────────

EndLabels::EndLabels(const Graph& g) {
    for (const LayNode& n : g.nodes) {
        taken_.push_back(n.box());
        for (const Beside& s : n.beside) taken_.push_back(s.box);
    }
    for (const LayEdge& e : g.edges) {
        if (e.lw > 0 && !e.curve.empty()) taken_.push_back(round_pt(e.label, e.lw, e.lh));
        Box all{};
        std::vector<Pt> pts;
        for (std::size_t i = 0; i + 3 < e.curve.size(); i += 3)
            for (int k = 0; k <= 10; ++k) {
                const double t = k / 10.0, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
                const Pt p{a * e.curve[i].x + b * e.curve[i + 1].x + c * e.curve[i + 2].x + d * e.curve[i + 3].x,
                           a * e.curve[i].y + b * e.curve[i + 1].y + c * e.curve[i + 2].y + d * e.curve[i + 3].y};
                if (pts.empty()) all = {p.x, p.y, 0, 0};
                else all.take({p.x, p.y, 0, 0});
                pts.push_back(p);
            }
        lines_.push_back(std::move(pts));
        reach_.push_back(all.grown(1));
    }
}

Pt EndLabels::place(int edge, bool at_start, double mark, double w, double h) {
    const auto& line = lines_[edge];
    if (line.size() < 2) return {};
    const Pt tip = at_start ? line.front() : line.back();
    Pt u{0, 1};
    for (std::size_t i = 0; i < line.size(); ++i) {   // the way the line leaves the box
        const Pt p = at_start ? line[i] : line[line.size() - 1 - i];
        if (const double n = std::hypot(p.x - tip.x, p.y - tip.y); n > 6) { u = {(p.x - tip.x) / n, (p.y - tip.y) / n}; break; }
    }
    const bool upright = std::abs(u.y) >= std::abs(u.x);
    // a line back to its own box: the texts go outside the loop, not in it
    const Pt other = at_start ? line.back() : line.front();
    const double first = upright ? (std::abs(other.y - tip.y) < 1 && tip.x < other.x ? -1 : 1) : (std::abs(other.x - tip.x) < 1 && tip.y > other.y ? -1 : 1);
    Pt best{};
    double least = 1e18;
    int tried = 0;
    for (const double back : {0.0, 8.0, 18.0, 30.0})
        for (const double side : {first, -first}) {
            Pt c;
            if (upright) c = {tip.x + side * (w / 2 + 7), tip.y + (u.y > 0 ? 1 : -1) * (std::max(mark * 0.6, h / 2 + 3) + back)};
            else c = {tip.x + (u.x > 0 ? 1 : -1) * (w / 2 + 5 + back), tip.y - side * (h / 2 + 7)};
            const Box b = round_pt(c, w, h);
            double bad = 0.1 * tried++;
            for (const Box& o : taken_) if (b.meets(o)) bad += 10;
            for (std::size_t i = 0; i < lines_.size(); ++i) {
                if (!b.meets(reach_[i])) continue;
                for (const Pt& p : lines_[i]) if (b.meets({p.x, p.y, 0.1, 0.1})) bad += 3;
            }
            if (bad < least) least = bad, best = c;
        }
    taken_.push_back(round_pt(best, w, h));
    return best;
}

namespace {

struct Member { std::string text; char sees = 0; bool fixed = false, open = false; };   // static, abstract
struct Class {
    std::string id, title;
    std::vector<std::string> kinds;        // <<interface>>
    std::vector<Member> fields, calls;
    int group = -1;
    bool told = false, note = false;       // named by more than a relation; a note on its own
    Label text;                            // a note's
    std::vector<Label> notes;
    std::vector<Beside> beside;
};
struct Relation { int from = 0, to = 0; Mark a = Mark::none, b = Mark::none; bool dashed = false; std::string at_from, at_to, text; };
struct Space { std::string name; int parent = -1; };

struct Chart {
    Dir dir = Dir::down;
    std::vector<Class> classes;
    std::vector<Relation> relations;
    std::vector<Space> spaces;
    std::map<std::string, int, std::less<>> by_id;
    Styles styles;
    int rows = 0;
    bool full = false;
};
constexpr int kMostRows = 6000;

/// "Map~String, List~int~~" as it is meant: Map<String, List<int>>.
[[nodiscard]] std::string generics(std::string_view s) {
    std::string out;
    auto left = std::ranges::count(s, '~');
    long depth = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '~') { out += s[i]; continue; }
        const bool named = i + 1 < s.size() && s[i + 1] != '~' && s[i + 1] != ' ' && s[i + 1] != ',' && s[i + 1] != ')';
        if (left > depth && named) out += '<', ++depth;
        else if (depth > 0) out += '>', --depth;
        else out += '~';
        --left;
    }
    return out;
}

[[nodiscard]] Member member(std::string_view s) {
    Member m;
    s = trim(s);
    if (!s.empty() && std::string_view("+-#~").contains(s.front())) m.sees = s.front(), s = trim(s.substr(1));
    // $ and * stand at the end, or right after the brackets
    const auto mark = [&](char c) { (c == '$' ? m.fixed : m.open) = true; };
    while (!s.empty() && (s.back() == '$' || s.back() == '*')) mark(s.back()), s = trim(s.substr(0, s.size() - 1));
    const auto close = s.rfind(')');
    if (close == std::string_view::npos || s.find('(') > close) { m.text = generics(plain(s)); return m; }
    auto gives = trim(s.substr(close + 1));
    while (!gives.empty() && (gives.front() == '$' || gives.front() == '*')) mark(gives.front()), gives = trim(gives.substr(1));
    if (gives.starts_with(':')) gives = trim(gives.substr(1));
    m.text = generics(plain(s.substr(0, close + 1)));
    if (!gives.empty()) m.text += ": " + generics(plain(gives));
    return m;
}

class Reader {
public:
    Reader(const Source& s, const FigureStyle& st, Chart& c, Problem& p) : c_(c), st_(st) {
        for (std::size_t i = 0; i < s.lines.size() && !c_.full; ++i) {
            if (const auto k = skip_description(s.lines, i); k > i) { i = k; continue; }
            if (!line(s.lines[i].text)) p.at(s.lines[i]);
        }
        for (const auto& [id, text] : notes_) {
            const auto it = c_.by_id.find(id);
            if (it == c_.by_id.end()) { p.say("There is no class " + id + " for a note"); continue; }
            Label l = note_label(st_, text);
            c_.classes[it->second].beside.push_back(note_size(l));
            c_.classes[it->second].notes.push_back(std::move(l));
        }
    }

private:
    Chart& c_;
    const FigureStyle& st_;
    std::vector<int> spaces_;
    int body_ = -1;                        // the class whose members are being read
    std::vector<std::pair<std::string, std::string>> notes_;

    int add(Class k) {
        if (len(c_.classes) >= kMostNodes) { c_.full = true; return 0; }
        c_.classes.push_back(std::move(k));
        return len(c_.classes) - 1;
    }

    /// `Name`, Name~T~, Name:::style: the class, made when it is new.
    int named(std::string_view raw, bool told) {
        std::string id = c_.styles.take(raw), title;
        std::erase(id, '`');
        title = generics(id);
        if (const auto t = id.find('~'); t != std::string::npos) {
            std::string bare(trim(std::string_view(id).substr(0, t)));
            if (const auto it = c_.styles.worn.find(id); it != c_.styles.worn.end()) {
                auto worn = it->second;
                c_.styles.worn[bare] = std::move(worn);
            }
            id = std::move(bare);
        }
        const auto [it, fresh] = c_.by_id.try_emplace(id, len(c_.classes));
        const int space = spaces_.empty() ? -1 : spaces_.back();
        if (fresh) it->second = add({.id = id, .title = title, .group = space});
        const int v = it->second;
        if (c_.full) return 0;
        Class& k = c_.classes[v];
        if (k.title == k.id && title != id) k.title = title;
        if (told) {
            k.told = true;
            if (k.group < 0) k.group = space;
        }
        return v;
    }

    void put(int v, std::string_view s) {
        while (s.ends_with(';')) s = trim(s.substr(0, s.size() - 1));
        if (s.empty() || c_.full) return;
        if (++c_.rows > kMostRows) { c_.full = true; return; }
        Class& k = c_.classes[v];
        k.told = true;
        if (s.starts_with("<<")) {
            if (const auto e = s.find(">>"); e != std::string_view::npos) { k.kinds.emplace_back(trim(s.substr(2, e - 2))); return; }
        }
        (s.contains('(') && s.contains(')') ? k.calls : k.fields).push_back(member(s));
    }

    /// The first place of `:` (not of `:::`) that is not in quotes.
    [[nodiscard]] static std::size_t colon(std::string_view s) noexcept {
        bool quoted = false;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '"' || s[i] == '`') quoted = !quoted;
            if (s[i] != ':' || quoted) continue;
            if (!s.substr(i).starts_with(":::")) return i;
            i += 2;
        }
        return std::string_view::npos;
    }

    /// A "--" or ".." between two names, with what stands at its ends.
    [[nodiscard]] bool relation(std::string_view s) {
        bool quoted = false;
        std::size_t at = std::string_view::npos;
        for (std::size_t i = 0; i + 1 < s.size(); ++i) {
            if (s[i] == '"' || s[i] == '`') quoted = !quoted;
            if (!quoted && (s.substr(i, 2) == "--" || s.substr(i, 2) == "..")) { at = i; break; }
        }
        if (at == std::string_view::npos || at == 0 || colon(s) < at) return false;
        Relation r{.dashed = s[at] == '.'};
        auto left = s.substr(0, at), right = s.substr(at + 2);
        struct End { std::string_view name; Mark mark; };
        const auto apart = [](char c) { return c == ' ' || c == '\t' || c == '"'; };   // the o of "Foo--Bar" is Foo's
        for (const auto& [n, m] : {End{"<|", Mark::triangle}, End{"()", Mark::lollipop}, End{"<", Mark::open}, End{"*", Mark::diamond_full}, End{"o", Mark::diamond}})
            if (left.ends_with(n) && (n != "o" || (left.size() > 1 && apart(left[left.size() - 2])))) { r.a = m, left.remove_suffix(n.size()); break; }
        for (const auto& [n, m] : {End{"|>", Mark::triangle}, End{"()", Mark::lollipop}, End{">", Mark::open}, End{"*", Mark::diamond_full}, End{"o", Mark::diamond}})
            if (right.starts_with(n) && (n != "o" || (right.size() > 1 && apart(right[1])))) { r.b = m, right.remove_prefix(n.size()); break; }
        if (const auto k = colon(right); k != std::string_view::npos) r.text = std::string(trim(right.substr(k + 1))), right = right.substr(0, k);
        left = trim(left), right = trim(right);
        if (left.ends_with('"')) if (const auto q = left.rfind('"', left.size() - 2); left.size() > 1 && q != std::string_view::npos) r.at_from = plain(left.substr(q + 1, left.size() - q - 2)), left = trim(left.substr(0, q));
        if (right.starts_with('"')) if (const auto q = right.find('"', 1); q != std::string_view::npos) r.at_to = plain(right.substr(1, q - 1)), right = trim(right.substr(q + 1));
        const auto name = [](std::string_view n) { return !n.empty() && (n.front() == '`' || n.find_first_of("(){}\"<>|") == std::string_view::npos) && !std::string_view("+-#~").contains(n.front()); };
        if (!name(left) || !name(right)) return false;
        body_ = -1;
        if (len(c_.relations) >= kMostEdges) { c_.full = true; return true; }
        r.from = named(left, false), r.to = named(right, false);
        c_.relations.push_back(std::move(r));
        return true;
    }

    [[nodiscard]] bool line(std::string_view s) {
        s = trim(s);
        if (body_ >= 0) {
            if (const auto e = s.find('}'); e != std::string_view::npos && s.find('{') > e) {
                put(body_, trim(s.substr(0, e)));
                body_ = -1;
                return true;
            }
            // a body not closed yet, while it is typed, does not eat what follows it
            const auto k = after_word(s, "class");
            if (!(k && k->contains('{')) && !after_word(s, "namespace")) {
                if (!relation(s)) put(body_, s);
                return true;
            }
            body_ = -1;
        }
        while (s.ends_with(';')) s = trim(s.substr(0, s.size() - 1));
        if (s.empty()) return true;
        if (s.front() == '}') {
            if (spaces_.empty()) return false;
            spaces_.pop_back();
            return true;
        }
        if (relation(s)) return true;
        if (const auto r = after_word(s, "direction")) {
            const auto d = direction(*r);
            if (d) c_.dir = *d;
            return d.has_value();
        }
        if (const auto r = after_word(s, "namespace")) {
            auto name = trim(r->substr(0, r->find('{')));
            if (name.empty()) return false;
            const std::string id = unquote(name);
            const int up = spaces_.empty() ? -1 : spaces_.back();
            for (int i = 0; i < len(c_.spaces); ++i) if (c_.spaces[i].name == id && c_.spaces[i].parent == up) { spaces_.push_back(i); return true; }
            if (len(c_.spaces) >= kMostGroups) { c_.full = true; return true; }
            spaces_.push_back(len(c_.spaces));
            c_.spaces.push_back({id, up});
            return true;
        }
        if (const auto r = after_word(s, "class")) return declare(trim(*r));
        if (const auto r = after_word(s, "note")) {
            auto t = trim(*r);
            const auto text = [](std::string_view q) { return unquote(trim(q)); };
            if (const auto to = after_word(t, "for")) {
                const auto n = to->find('"');
                if (n == std::string_view::npos) return false;
                std::string id(trim(to->substr(0, n)));
                std::erase(id, '`');
                notes_.emplace_back(id, text(to->substr(n)));
                return true;
            }
            if (!t.starts_with('"')) return false;
            const int v = add({.group = spaces_.empty() ? -1 : spaces_.back(), .note = true});
            if (!c_.full) c_.classes[v].text = note_label(st_, text(t));
            return true;
        }
        if (s.starts_with("<<")) {
            const auto e = s.find(">>");
            if (e == std::string_view::npos || trim(s.substr(e + 2)).empty()) return false;
            put(named(trim(s.substr(e + 2)), true), s.substr(0, e + 2));
            return true;
        }
        if (says_nothing(s) || c_.styles.read(s, false)) return true;
        const auto k = colon(s);
        const auto id = trim(s.substr(0, k));
        if (id.empty() || (id.front() != '`' && id.find_first_of(" \t(){}\"<>|") != std::string_view::npos)) return false;
        const int v = named(id, true);
        if (k != std::string_view::npos) put(v, trim(s.substr(k + 1)));
        return true;
    }

    /// What follows "class".
    [[nodiscard]] bool declare(std::string_view r) {
        std::size_t n = 0;
        bool quoted = false;
        for (; n < r.size(); ++n) {
            if (r[n] == '`') quoted = !quoted;
            if (!quoted && (r[n] == '{' || r[n] == '[' || r[n] == '"' || r.substr(n).starts_with("<<"))) break;
        }
        const auto id = trim(r.substr(0, n));
        if (id.empty()) return false;
        const int v = named(id, true);
        if (c_.full) return true;
        auto rest = trim(r.substr(n));
        if (rest.starts_with('[')) {
            const auto q = rest.find('"');
            const auto e = q == std::string_view::npos ? q : rest.find('"', q + 1);
            const auto close = rest.find(']', e == std::string_view::npos ? 0 : e);
            if (close == std::string_view::npos) return false;
            c_.classes[v].title = plain(unquote(rest.substr(1, close - 1)));
            rest = trim(rest.substr(close + 1));
        }
        if (rest.starts_with(":::")) {
            const auto e = std::min(rest.find_first_of(" \t{"), rest.size());
            c_.styles.worn[c_.classes[v].id].emplace_back(rest.substr(3, e - std::min<std::size_t>(e, 3)));
            rest = trim(rest.substr(e));
        }
        if (rest.starts_with("<<")) {
            const auto e = rest.find(">>");
            if (e == std::string_view::npos) return false;
            put(v, rest.substr(0, e + 2));
            rest = trim(rest.substr(e + 2));
        }
        if (!rest.starts_with('{')) return rest.empty();
        rest = trim(rest.substr(1));
        const auto e = rest.find('}');
        put(v, trim(rest.substr(0, e)));
        if (e == std::string_view::npos) body_ = v;
        return true;
    }
};

/// The sizes a class's box is made of.
struct Rows {
    double k, px, row, head, small;
    explicit Rows(const FigureStyle& st) : k(st.px / 14), px(st.px * 0.92), row(st.px * 1.5), head(st.px * 1.4), small(st.px * 0.82) {}
    [[nodiscard]] double top(const Class& c) const { return 18 * k + head + len(c.kinds) * small * 1.35; }
    [[nodiscard]] double part(const std::vector<Member>& m) const { return m.empty() ? 0 : len(m) * row + 10 * k; }
};

[[nodiscard]] bool only_name(const Class& c) { return c.fields.empty() && c.calls.empty(); }

void draw(Canvas& c, Class& k, const LayNode& n, const Css& css, bool bare) {
    const FigureStyle& st = c.st;
    const Box b = n.box();
    if (k.note) { draw_note(c, b, k.text); return; }
    const BoxLook l = look_of(css, st);
    const Rows z(st);
    const std::string on = l.fill == "none" ? st.ground : l.fill, soft = mix(l.ink, on, 0.3);
    c.on(Canvas::nodes);
    if (bare) {   // an interface at a lollipop's end is only its name
        c.text(n.at, k.title, {ink_on(st.ground, st), st.px, true});
        return;
    }
    c.rect(b, 6 * z.k, {.fill = l.fill, .stroke = l.line, .width = l.width, .dash = l.dash});
    double y = b.y + 9 * z.k;
    for (const auto& kind : k.kinds) {
        c.text({b.cx(), y + z.small * 0.675}, "«" + plain(kind) + "»", {.colour = soft, .px = z.small});
        y += z.small * 1.35;
    }
    const bool abstract = std::ranges::any_of(k.kinds, [](const std::string& s) { return lower(s) == "abstract"; });
    c.text({b.cx(), y + z.head / 2}, k.title, {.colour = l.ink, .px = st.px, .bold = true, .italic = abstract || css.italic});
    y = b.y + z.top(k);
    for (const auto* part : {&k.fields, &k.calls}) {
        if (part->empty()) continue;
        c.line({b.x, y}, {b.right(), y}, {.stroke = l.line, .width = 1});
        y += 5 * z.k;
        for (const Member& m : *part) {
            const double mid = y + z.row / 2, x = b.x + 24 * z.k;
            if (m.sees) {
                const std::string& tone = st.tones[m.sees == '+' ? 1 : m.sees == '-' ? 3 : m.sees == '#' ? 2 : 0];
                c.text({b.x + 14 * z.k, mid}, std::string(1, m.sees), {.colour = contrast(tone, on) >= 3 ? tone : l.ink, .px = z.px, .bold = true});
            }
            c.text({x, mid}, m.text, {.colour = l.ink, .px = z.px, .italic = m.open, .anchor = Anchor::start});
            if (m.fixed) c.line({x, mid + z.px * 0.52}, {x + text_width(st, m.text, z.px), mid + z.px * 0.52}, {.stroke = l.ink, .width = 0.9});
            y += z.row;
        }
        y += 5 * z.k;
    }
    draw_beside(c, n, k.notes);
}

} // namespace

Figure draw_class(const Source& s, const FigureStyle& st, Sketch* said) {
    Chart c;
    Problem problem;
    const Reader reader(s, st, c, problem);
    if (c.full) return failed("This diagram is too large to draw");
    if (c.classes.empty()) return failed(problem.text.empty() ? "There is nothing in this diagram yet" : problem.text);

    Graph g;
    g.dir = c.dir;
    g.stem = 18;
    const bool across = c.dir == Dir::left || c.dir == Dir::right;
    double ends = 0;                       // the widest text at a line's end
    std::vector<char> bare(c.classes.size(), 0);
    for (const Relation& r : c.relations) {
        for (const auto& t : {r.at_from, r.at_to}) ends = std::max(ends, std::min(text_width(st, t, st.px * 0.85), st.px * 9.0));
        if (r.a == Mark::lollipop) bare[r.from] = 1;
        if (r.b == Mark::lollipop) bare[r.to] = 1;
    }
    g.rank_gap = across ? 56 + ends : ends > 0 ? 68 : 58;
    const Rows z(st);
    for (int i = 0; i < len(c.classes); ++i) {
        Class& k = c.classes[i];
        LayNode n{.group = k.group};
        if (k.note) {
            const Beside b = note_size(k.text);
            n.w = b.w, n.h = b.h;
        } else {
            bare[i] = bare[i] && !k.told;
            k.title = fitted(st, k.title, st.px, st.px * 30, true);
            double w = text_width(st, k.title, st.px, true) + 32 * z.k;
            for (const auto& t : k.kinds) w = std::max(w, text_width(st, "«" + plain(t) + "»", z.small) + 28 * z.k);
            for (auto* part : {&k.fields, &k.calls})
                for (Member& m : *part) m.text = fitted(st, m.text, z.px, st.px * 36), w = std::max(w, text_width(st, m.text, z.px) + 38 * z.k);
            n.w = bare[i] ? w - 20 * z.k : std::max(w, 76 * z.k);
            n.h = bare[i] ? z.head + 4 * z.k : z.top(k) + z.part(k.fields) + z.part(k.calls) + (only_name(k) ? 2 * z.k : 0);
            n.beside = k.beside;
        }
        g.nodes.push_back(std::move(n));
    }
    std::vector<Label> titles, tags;
    for (const Space& p : c.spaces) {
        LayGroup lg{.parent = p.parent};
        titles.push_back(group_title(st, p.name, lg));
        g.groups.push_back(lg);
    }
    for (const Relation& r : c.relations) {
        LayEdge e{.from = r.from, .to = r.to};
        tags.push_back(label(st, unquote(r.text), st.px * 0.88, st.px * 13));
        if (!tags.back().empty()) e.lw = tags.back().w + 8, e.lh = tags.back().h + 2;
        g.edges.push_back(std::move(e));
    }
    if (said) {
        said->take(g);
        for (int i = 0; i < len(c.classes); ++i) {
            const Class& k = c.classes[i];
            Sketch::Node& n = said->nodes[i];
            if (k.note) { n.rows = Sketch::rows(k.text), n.shape = Sketch::Shape::note; continue; }
            if (bare[i]) n.shape = Sketch::Shape::bare;
            for (const auto& kind : k.kinds) n.rows.push_back({"«" + plain(kind) + "»"});
            n.rows.push_back({k.title, false, false, true});
            for (const auto* part : {&k.fields, &k.calls}) {
                if (part->empty()) continue;
                n.rows.push_back({.rule = true});
                for (const Member& m : *part) n.rows.push_back({(m.sees ? std::string(1, m.sees) : " ") + m.text, false, true});
            }
            for (const Label& note : k.notes) {
                said->nodes.push_back({Sketch::rows(note), Sketch::Shape::note, k.group});
                said->edges.push_back({.from = i, .to = len(said->nodes) - 1, .pen = Sketch::Pen::dotted});
            }
        }
        for (int i = 0; i < len(c.spaces); ++i) said->groups[i].title = plain(c.spaces[i].name);
        for (int i = 0; i < len(c.relations); ++i) {
            const Relation& r = c.relations[i];
            Sketch::Edge& e = said->edges[i];
            e.text = Sketch::lines(tags[i]), e.a = r.a, e.b = r.b, e.at_from = std::string(trim(r.at_from)), e.at_to = std::string(trim(r.at_to));
            if (r.dashed) e.pen = Sketch::Pen::dotted;
        }
        Figure f;
        f.error = problem.text;
        return f;
    }
    if (!lay_out(g)) return failed("This diagram is too large to draw");

    Canvas cv(st);
    for (int i = 0; i < len(g.groups); ++i) draw_group(cv, g, i, titles[i], {});
    EndLabels at_ends(g);
    const double px = st.px * 0.85;
    for (int i = 0; i < len(c.relations); ++i) {
        const Relation& r = c.relations[i];
        const LayEdge& e = g.edges[i];
        if (e.curve.empty()) continue;
        cv.on(Canvas::edges).edge(e.curve, {.colour = cv.edge_ink, .dash = r.dashed ? "5 4" : "", .from = r.a, .to = r.b});
        cv.on(Canvas::over).tag(e.label, tags[i]);
        for (const bool start : {true, false}) {
            const std::string t = fitted(st, start ? r.at_from : r.at_to, px, st.px * 9);
            if (trim(t).empty()) continue;
            const Pt p = at_ends.place(i, start, 16, text_width(st, t, px), px * 1.2);
            cv.on(Canvas::over).text(p, t, {.colour = mix(st.dim, st.ink, 0.4), .px = px});
        }
    }
    for (int i = 0; i < len(c.classes); ++i) draw(cv, c.classes[i], g.nodes[i], c.styles.of(c.classes[i].id), bare[i]);
    Figure f = cv.finish(s.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
