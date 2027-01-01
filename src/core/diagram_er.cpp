// Entity relationship diagrams: tables of attributes, joined by lines whose
// ends say how many.

#include "diagram_detail.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>

namespace eemacs::core::diagram {

namespace {

struct Attribute { std::string type, name, keys, note; };
struct Entity { std::string id, title; std::vector<Attribute> rows; std::array<double, 4> wide{}; };
struct Relation { int from = 0, to = 0; Mark a = Mark::one, b = Mark::one; bool dashed = false; std::string text; };

struct Chart {
    Dir dir = Dir::down;
    std::vector<Entity> entities;
    std::vector<Relation> relations;
    std::map<std::string, int, std::less<>> by_id;
    Styles styles;
    int rows = 0;
    bool full = false;
};
constexpr int kMostRows = 6000;

class Reader {
public:
    Reader(const Source& s, Chart& c, Problem& p) : c_(c) {
        for (std::size_t i = 0; i < s.lines.size() && !c_.full; ++i) {
            if (const auto k = skip_description(s.lines, i); k > i) { i = k; continue; }
            if (!line(s.lines[i].text)) p.at(s.lines[i]);
        }
    }

private:
    Chart& c_;
    int body_ = -1;                        // the entity whose attributes are being read

    int entity(std::string_view id) {
        const auto [it, fresh] = c_.by_id.try_emplace(std::string(id), len(c_.entities));
        if (!fresh) return it->second;
        if (len(c_.entities) >= kMostNodes) { c_.full = true; return it->second = 0; }
        c_.entities.push_back({.id = std::string(id), .title = std::string(id)});
        return it->second;
    }

    /// Takes a name, in quotes or not, off the front of `s`; "" when there is none.
    [[nodiscard]] static std::string name(std::string_view& s) {
        s = trim(s);
        std::string out;
        if (s.starts_with('"')) {
            const auto e = s.find('"', 1);
            if (e == std::string_view::npos) return out;
            out = std::string(s.substr(1, e - 1));
            s = trim(s.substr(e + 1));
            return out;
        }
        std::size_t n = 0;
        const auto fits = [&](std::size_t i) {
            const auto c = static_cast<unsigned char>(s[i]);
            if (std::isalnum(c) || c == '_' || c >= 0x80) return true;
            // LINE-ITEM and a.b, but not the line in "a--b"
            return (c == '-' || c == '.') && i > 0 && i + 1 < s.size() && (std::isalnum(static_cast<unsigned char>(s[i + 1])) || s[i + 1] == '_');
        };
        while (n < s.size() && fits(n)) ++n;
        out = std::string(s.substr(0, n));
        s = trim(s.substr(n));
        return out;
    }

    /// The entity at the front of `s`, with its [title] and :::styles.
    [[nodiscard]] int one(std::string_view& s) {
        const std::string id = name(s);
        if (id.empty()) return -1;
        const int v = entity(id);
        if (c_.full) return v;
        if (s.starts_with('[')) {
            const auto e = s.find(']');
            if (e == std::string_view::npos) return -1;
            c_.entities[v].title = plain(unquote(s.substr(1, e - 1)));
            s = trim(s.substr(e + 1));
        }
        if (s.starts_with(":::")) {
            const auto e = std::min(s.find_first_of(" \t{|}", 3), s.size());
            for (auto& cls : split(s.substr(3, e - 3), ',')) c_.styles.worn[id].push_back(std::move(cls));
            s = trim(s.substr(e));
        }
        return v;
    }

    /// How many, as signs or in words.
    [[nodiscard]] static std::optional<Mark> many(std::string_view& s) {
        struct Said { std::string_view name; Mark mark; };
        static constexpr std::array<Said, 24> kAll{{
            {"||", Mark::one}, {"|o", Mark::zero_one}, {"o|", Mark::zero_one}, {"}|", Mark::one_many}, {"|{", Mark::one_many}, {"}o", Mark::zero_many}, {"o{", Mark::zero_many},
            {"one or zero", Mark::zero_one}, {"zero or one", Mark::zero_one}, {"one or more", Mark::one_many}, {"one or many", Mark::one_many},
            {"many(1)", Mark::one_many}, {"1+", Mark::one_many}, {"zero or more", Mark::zero_many}, {"zero or many", Mark::zero_many}, {"many(0)", Mark::zero_many}, {"0+", Mark::zero_many},
            {"only one", Mark::one}, {"many", Mark::zero_many}, {"one", Mark::one}, {"1", Mark::one}, {"u|", Mark::one}, {"|u", Mark::one}, {"0", Mark::zero_one}}};
        s = trim(s);
        for (const auto& [n, m] : kAll) {
            if (!s.starts_with(n)) continue;
            const bool word = std::isalnum(static_cast<unsigned char>(n.front())) && n != "o|" && n != "o{" && n != "u|";
            if (word && s.size() > n.size() && s[n.size()] != ' ' && s[n.size()] != '\t') continue;
            s = trim(s.substr(n.size()));
            return m;
        }
        return std::nullopt;
    }

    [[nodiscard]] bool line(std::string_view s) {
        s = trim(s);
        if (body_ >= 0) {
            if (s.front() == '}') {
                body_ = -1;
                s = trim(s.substr(1));
                return s.empty() || line(s);
            }
            // a table not closed yet, while it is typed, does not eat the relations after it
            if (!joins(s)) {
                const bool last = s.ends_with('}');
                if (last) s = trim(s.substr(0, s.size() - 1));
                const bool good = s.empty() || attribute(s);
                if (last) body_ = -1;
                return good;
            }
            body_ = -1;
        }
        while (s.ends_with(';')) s = trim(s.substr(0, s.size() - 1));
        if (s.empty()) return true;
        if (!joins(s)) {
            if (const auto r = after_word(s, "direction")) {
                const auto d = direction(*r);
                if (d) c_.dir = *d;
                return d.has_value();
            }
            if (says_nothing(s) || c_.styles.read(s, true)) return true;
        }
        const int a = one(s);
        if (a < 0) return false;
        if (s.empty() || c_.full) return true;
        if (s.front() == '{') {
            body_ = a;
            s = trim(s.substr(1));
            return s.empty() || line(s);
        }
        Relation r{.from = a};
        const auto from = many(s);
        if (!from) return false;
        if (s.starts_with("--")) s = s.substr(2);
        else if (s.starts_with("..") || s.starts_with(".-") || s.starts_with("-.")) r.dashed = true, s = s.substr(2);
        else if (const auto x = after_word(s, "optionally to")) r.dashed = true, s = *x;
        else if (const auto y = after_word(s, "to")) s = *y;
        else return false;
        const auto to = many(s);
        if (!to) return false;
        r.a = *from, r.b = *to;
        r.to = one(s);
        if (r.to < 0) return false;
        if (len(c_.relations) >= kMostEdges) { c_.full = true; return true; }
        if (s.starts_with(':')) r.text = unquote(trim(s.substr(1)));
        else if (!s.empty()) return false;
        c_.relations.push_back(std::move(r));
        return true;
    }

    /// Whether a line is a relation: a name, how many, and a line or "to".
    [[nodiscard]] static bool joins(std::string_view s) {
        if (name(s).empty()) return false;
        if (s.starts_with('[')) s = s.substr(std::min(s.find(']'), s.size() - 1) + 1);
        if (!many(s)) return false;
        return s.starts_with("--") || s.starts_with("..") || s.starts_with(".-") || s.starts_with("-.") || after_word(s, "to") || after_word(s, "optionally to");
    }

    /// "type name PK, FK "what it is""
    [[nodiscard]] bool attribute(std::string_view s) {
        if (++c_.rows > kMostRows) { c_.full = true; return true; }
        const auto word = [&] {
            int deep = 0;
            std::size_t n = 0;
            for (; n < s.size(); ++n) {
                if (s[n] == '(') ++deep;
                if (s[n] == ')') --deep;
                if (deep <= 0 && (s[n] == ' ' || s[n] == '\t' || s[n] == '"')) break;
            }
            std::string w(s.substr(0, n));
            s = trim(s.substr(n));
            return w;
        };
        Attribute a;
        if (const auto q = s.find('"'); q != std::string_view::npos) {
            const auto e = s.find('"', q + 1);
            a.note = plain(s.substr(q + 1, e == std::string_view::npos ? e : e - q - 1));
            s = trim(s.substr(0, q));
        }
        a.type = word(), a.name = word();
        if (a.name.starts_with('*')) a.name.erase(0, 1), a.keys = "PK";
        for (const auto& k : split(s, ',')) if (!k.empty()) a.keys += (a.keys.empty() ? "" : ", ") + k;
        const bool good = !a.name.empty();
        c_.entities[body_].rows.push_back(std::move(a));
        return good;
    }
};

/// The sizes a table is made of.
struct Rows {
    double k, px, row, head, gap;
    explicit Rows(const FigureStyle& st) : k(st.px / 14), px(st.px * 0.9), row(st.px * 1.72), head(st.px * 1.4 + 16 * k), gap(16 * k) {}
};

void measure(Entity& e, LayNode& n, const FigureStyle& st) {
    const Rows z(st);
    e.title = fitted(st, plain(e.title), st.px, st.px * 30, true);
    double w = 0;
    for (Attribute& a : e.rows) {
        a.type = fitted(st, a.type, z.px, st.px * 16), a.name = fitted(st, a.name, z.px, st.px * 20);
        a.keys = fitted(st, a.keys, z.px * 0.86, st.px * 8, true), a.note = fitted(st, a.note, z.px, st.px * 24);
        e.wide[0] = std::max(e.wide[0], text_width(st, a.type, z.px)), e.wide[1] = std::max(e.wide[1], text_width(st, a.name, z.px));
        e.wide[2] = std::max(e.wide[2], text_width(st, a.keys, z.px * 0.86, true)), e.wide[3] = std::max(e.wide[3], text_width(st, a.note, z.px));
    }
    for (const double x : e.wide) if (x > 0) w += x + z.gap;
    const double name = text_width(st, e.title, st.px, true) + 32 * z.k, least = std::max({name, 92 * z.k, w + 8 * z.k});
    // what the name needs beyond the columns goes to the names' column
    if (!e.rows.empty()) e.wide[1] += least - (w + 8 * z.k);
    n.w = least;
    n.h = e.rows.empty() ? z.head + 8 * z.k : z.head + len(e.rows) * z.row;
}

void draw(Canvas& c, const Entity& e, const LayNode& n, const Css& css) {
    const FigureStyle& st = c.st;
    const Rows z(st);
    const Box b = n.box();
    const BoxLook l = look_of(css, st);
    const std::string on = l.fill == "none" ? st.ground : l.fill;
    c.on(Canvas::nodes);
    if (e.rows.empty()) {
        c.rect(b, 6 * z.k, {.fill = l.fill, .stroke = l.line, .width = l.width, .dash = l.dash});
        c.text(n.at, e.title, {.colour = l.ink, .px = st.px, .bold = true});
        return;
    }
    // the rows on the page's colour, the name on the box's
    const double r = 6 * z.k, y0 = b.y + z.head;
    const std::string paper = mix(st.ground, on, 0.35), other = mix(st.ground, on, 0.7), ink = ink_on(paper, st), soft = mix(ink, paper, 0.3);
    const std::string key = readable(st.accent, paper, st);
    c.rect(b, r, {.fill = paper});
    for (int i = 1; i < len(e.rows); i += 2) {
        const Box row{b.x, y0 + i * z.row, b.w, z.row};
        if (i + 1 < len(e.rows)) { c.rect(row, 0, {.fill = other}); continue; }
        Path d;   // the last one has the box's corners
        d.move({row.x, row.y}).to({row.right(), row.y}).to({row.right(), row.bottom() - r}).arc(r, r, false, true, {row.right() - r, row.bottom()}).to({row.x + r, row.bottom()}).arc(r, r, false, true, {row.x, row.bottom() - r}).close();
        c.path(d.d(), {.fill = other}, row);
    }
    Path top;
    top.move({b.x, y0}).to({b.x, b.y + r}).arc(r, r, false, true, {b.x + r, b.y}).to({b.right() - r, b.y}).arc(r, r, false, true, {b.right(), b.y + r}).to({b.right(), y0}).close();
    c.path(top.d(), {.fill = on}, {b.x, b.y, b.w, z.head});
    c.line({b.x, y0}, {b.right(), y0}, {.stroke = l.line, .width = 1});
    c.rect(b, r, {.stroke = l.line, .width = l.width, .dash = l.dash});
    c.text({b.cx(), b.y + z.head / 2}, e.title, {.colour = l.ink, .px = st.px, .bold = true});
    for (int i = 0; i < len(e.rows); ++i) {
        const Attribute& a = e.rows[i];
        const double y = y0 + (i + 0.5) * z.row;
        double x = b.x + 4 * z.k + z.gap / 2;
        const auto cell = [&](int col, const std::string& t, const Ink& how) {
            if (e.wide[col] <= 0) return;
            c.text({x, y}, t, how);
            x += e.wide[col] + z.gap;
        };
        cell(0, a.type, {.colour = soft, .px = z.px, .anchor = Anchor::start});
        cell(1, a.name, {.colour = ink, .px = z.px, .anchor = Anchor::start});
        cell(2, a.keys, {.colour = key, .px = z.px * 0.86, .bold = true, .anchor = Anchor::start});
        cell(3, a.note, {.colour = soft, .px = z.px, .italic = true, .anchor = Anchor::start});
    }
}

} // namespace

Figure draw_er(const Source& s, const FigureStyle& st, Sketch* said) {
    Chart c;
    Problem problem;
    const Reader reader(s, c, problem);
    if (c.full) return failed("This diagram is too large to draw");
    if (c.entities.empty()) return failed(problem.text.empty() ? "There is nothing in this diagram yet" : problem.text);

    Graph g;
    g.dir = c.dir;
    g.stem = 20;                           // a crow's foot and its ring
    g.rank_gap = 64;
    g.node_gap = 44;
    for (Entity& e : c.entities) {
        LayNode n;
        measure(e, n, st);
        g.nodes.push_back(std::move(n));
    }
    std::vector<Label> tags;
    for (const Relation& r : c.relations) {
        LayEdge e{.from = r.from, .to = r.to};
        tags.push_back(label(st, r.text, st.px * 0.88, st.px * 13));
        if (!tags.back().empty()) e.lw = tags.back().w + 8, e.lh = tags.back().h + 2;
        g.edges.push_back(std::move(e));
    }
    if (said) {
        said->take(g);
        const auto cells = [&](std::string_view t) { return static_cast<int>(std::lround(text_width(st, t, st.px) / text_width(st, " ", st.px))); };
        for (int i = 0; i < len(c.entities); ++i) {
            const Entity& en = c.entities[i];
            auto& rows = said->nodes[i].rows;
            rows.push_back({en.title, false, false, true});
            if (!en.rows.empty()) rows.push_back({.rule = true});
            std::array<int, 3> wide{};
            for (const Attribute& a : en.rows) wide = {std::max(wide[0], cells(a.type)), std::max(wide[1], cells(a.name)), std::max(wide[2], cells(a.keys))};
            for (const Attribute& a : en.rows) {
                std::string t;
                int at = 0, to = 0;
                for (int k = 0; k < 4; ++k) {
                    const std::string& part = k == 0 ? a.type : k == 1 ? a.name : k == 2 ? a.keys : a.note;
                    if (!part.empty()) t.append(static_cast<std::size_t>(std::max(0, to - at)), ' '), at = to + cells(part), t += part;
                    if (k < 3 && wide[k] > 0) to += wide[k] + 2;
                }
                rows.push_back({std::move(t), false, true});
            }
        }
        const auto many = [](Mark m) { return m == Mark::zero_one ? "0..1" : m == Mark::one_many ? "1..*" : m == Mark::zero_many ? "0..*" : "1"; };
        for (int i = 0; i < len(c.relations); ++i) {
            const Relation& r = c.relations[i];
            Sketch::Edge& e = said->edges[i];
            e.text = Sketch::lines(tags[i]), e.at_from = many(r.a), e.at_to = many(r.b);
            if (r.dashed) e.pen = Sketch::Pen::dotted;
        }
        Figure f;
        f.error = problem.text;
        return f;
    }
    if (!lay_out(g)) return failed("This diagram is too large to draw");

    Canvas cv(st);
    for (int i = 0; i < len(c.relations); ++i) {
        const Relation& r = c.relations[i];
        const LayEdge& e = g.edges[i];
        if (e.curve.empty()) continue;
        cv.on(Canvas::edges).edge(e.curve, {.colour = cv.edge_ink, .dash = r.dashed ? "5 4" : "", .from = r.a, .to = r.b});
        cv.on(Canvas::over).tag(e.label, tags[i]);
    }
    for (int i = 0; i < len(c.entities); ++i) draw(cv, c.entities[i], g.nodes[i], c.styles.of(c.entities[i].id));
    Figure f = cv.finish(s.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
