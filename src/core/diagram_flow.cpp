// eemacs::core — flowchart / graph: Mermaid's boxes and arrows, read leniently
// (a line that makes no sense is named, the rest is drawn).

#include "diagram_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>

namespace eemacs::core::diagram {

namespace {

enum class Shape : std::uint8_t {
    rect, round, stadium, sub, cylinder, circle, circle2, diamond, hexagon, lean_right, lean_left, trap, trap_flip, flag, ellipse,
    text, doc, docs, delay, disk, lying, stack, card, bar, dot, stop, triangle, triangle_flip, hourglass, sloped, window, divided, lined, tagged, display, cloud, note, bolt
};

constexpr double kPi = std::numbers::pi;

[[nodiscard]] Shape shape_named(std::string_view s) {
    struct Named { std::string_view name; Shape shape; };
    constexpr auto kNames = std::to_array<Named>({
        {"rect", Shape::rect}, {"rounded", Shape::round}, {"event", Shape::round}, {"stadium", Shape::stadium}, {"pill", Shape::stadium}, {"terminal", Shape::stadium},
        {"fr-rect", Shape::sub}, {"subproc", Shape::sub}, {"subprocess", Shape::sub}, {"subroutine", Shape::sub}, {"framed-rectangle", Shape::sub},
        {"cyl", Shape::cylinder}, {"db", Shape::cylinder}, {"database", Shape::cylinder}, {"cylinder", Shape::cylinder}, {"circle", Shape::circle}, {"circ", Shape::circle},
        {"dbl-circ", Shape::circle2}, {"double-circle", Shape::circle2}, {"diam", Shape::diamond}, {"diamond", Shape::diamond}, {"decision", Shape::diamond}, {"question", Shape::diamond},
        {"hex", Shape::hexagon}, {"hexagon", Shape::hexagon}, {"prepare", Shape::hexagon}, {"lean-r", Shape::lean_right}, {"lean-right", Shape::lean_right}, {"in-out", Shape::lean_right},
        {"lean-l", Shape::lean_left}, {"lean-left", Shape::lean_left}, {"out-in", Shape::lean_left}, {"trap-b", Shape::trap}, {"trapezoid", Shape::trap}, {"trapezoid-bottom", Shape::trap}, {"priority", Shape::trap},
        {"trap-t", Shape::trap_flip}, {"inv-trapezoid", Shape::trap_flip}, {"trapezoid-top", Shape::trap_flip}, {"manual", Shape::trap_flip}, {"odd", Shape::flag}, {"ellipse", Shape::ellipse},
        {"text", Shape::text}, {"doc", Shape::doc}, {"document", Shape::doc}, {"docs", Shape::docs}, {"documents", Shape::docs}, {"st-doc", Shape::docs}, {"stacked-document", Shape::docs},
        {"lin-doc", Shape::doc}, {"tag-doc", Shape::doc}, {"delay", Shape::delay}, {"half-rounded-rectangle", Shape::delay}, {"lin-cyl", Shape::disk}, {"disk", Shape::disk}, {"lined-cylinder", Shape::disk},
        {"h-cyl", Shape::lying}, {"das", Shape::lying}, {"horizontal-cylinder", Shape::lying}, {"st-rect", Shape::stack}, {"procs", Shape::stack}, {"processes", Shape::stack}, {"stacked-rectangle", Shape::stack},
        {"notch-rect", Shape::card}, {"card", Shape::card}, {"notched-rectangle", Shape::card}, {"notch-pent", Shape::card}, {"loop-limit", Shape::card}, {"fork", Shape::bar}, {"join", Shape::bar},
        {"sm-circ", Shape::dot}, {"start", Shape::dot}, {"small-circle", Shape::dot}, {"f-circ", Shape::dot}, {"junction", Shape::dot}, {"filled-circle", Shape::dot},
        {"fr-circ", Shape::stop}, {"stop", Shape::stop}, {"framed-circle", Shape::stop}, {"tri", Shape::triangle}, {"extract", Shape::triangle}, {"triangle", Shape::triangle},
        {"flip-tri", Shape::triangle_flip}, {"manual-file", Shape::triangle_flip}, {"flipped-triangle", Shape::triangle_flip}, {"hourglass", Shape::hourglass}, {"collate", Shape::hourglass},
        {"sl-rect", Shape::sloped}, {"manual-input", Shape::sloped}, {"sloped-rectangle", Shape::sloped}, {"win-pane", Shape::window}, {"internal-storage", Shape::window}, {"window-pane", Shape::window},
        {"div-rect", Shape::divided}, {"div-proc", Shape::divided}, {"divided-process", Shape::divided}, {"lin-rect", Shape::lined}, {"lin-proc", Shape::lined}, {"lined-process", Shape::lined}, {"shaded-process", Shape::lined},
        {"tag-rect", Shape::tagged}, {"tag-proc", Shape::tagged}, {"tagged-process", Shape::tagged}, {"curv-trap", Shape::display}, {"display", Shape::display}, {"curved-trapezoid", Shape::display},
        {"cloud", Shape::cloud}, {"note", Shape::note}, {"bolt", Shape::bolt}, {"com-link", Shape::bolt}, {"lightning-bolt", Shape::bolt}});
    for (const auto& n : kNames)
        if (n.name == s) return n.shape;
    return Shape::rect;
}

struct Node {
    std::string id, text;
    bool labelled = false;
    Shape shape = Shape::rect;
    int group = -1;
    std::vector<std::string> classes;
    Css own;
    Label label;
};
enum class Kind : std::uint8_t { solid, dotted, thick, hidden };
struct Link { int from = 0, to = 0; Kind kind = Kind::solid; Mark a = Mark::none, b = Mark::none; int length = 1; std::string text; Css own; };
struct Sub { std::string id, title; int parent = -1; std::optional<Dir> dir; std::vector<int> met; std::vector<std::string> classes; Css own; };

struct Chart {
    Dir dir = Dir::down;
    std::vector<Node> nodes;
    std::vector<Link> links;
    std::vector<Sub> subs;
    std::map<std::string, int, std::less<>> by_id;
    std::map<std::string, Css, std::less<>> classes;
    Css every_link;
};

class Reader {
public:
    Reader(const Source& s, Chart& c, Problem& p) : c_(c), p_(p) {
        std::string_view head = s.head;
        const auto n = std::min(head.find_first_of(" \t;"), head.size());
        if (const auto d = direction(head.substr(0, n))) c.dir = *d, head = trim(head.substr(n));
        while (head.starts_with(';')) head = trim(head.substr(1));
        if (!head.empty()) line({std::string(head), 1, 0});
        for (std::size_t i = 0; i < s.lines.size() && !full_; ++i) {
            Line l = s.lines[i];
            // a quoted text, or a @{...}, may go on over lines; but one left open while typing must not eat the rest
            if (const std::size_t to = goes_on(s.lines, i); to > i)
                for (; i < to; ++i) l.text += '\n' + s.lines[i + 1].text;
            line(l);
        }
        while (!open_.empty()) close();
    }
    [[nodiscard]] bool full() const noexcept { return full_; }

private:
    Chart& c_;
    Problem& p_;
    std::vector<int> open_;
    std::string_view s_;
    std::size_t i_ = 0;
    bool full_ = false, bad_ = false, skipping_ = false;

    [[nodiscard]] static std::size_t goes_on(const std::vector<Line>& ls, std::size_t i) {
        const auto quotes = [](std::string_view t) { return std::ranges::count(t, '"'); };
        const std::string& t = ls[i].text;
        const std::size_t last = std::min(ls.size(), i + 30);
        if (quotes(t) % 2 == 1) {
            for (std::size_t k = i + 1; k < last; ++k)
                if (const auto q = quotes(ls[k].text); q % 2 == 1) return k;
                else if (q > 0) break;
        } else if (const auto at = t.rfind("@{"); at != std::string::npos && t.find('}', at) == std::string::npos) {
            for (std::size_t k = i + 1; k < last; ++k) {
                if (ls[k].text.find('}') != std::string::npos) return k;
                if (ls[k].text.find("--") != std::string::npos || ls[k].text.find('[') != std::string::npos) break;
            }
        }
        return i;
    }

    [[nodiscard]] char at(std::size_t k = 0) const { return i_ + k < s_.size() ? s_[i_ + k] : '\0'; }
    [[nodiscard]] bool here(std::string_view t) const { return s_.substr(std::min(i_, s_.size())).starts_with(t); }
    void blank() { while (at() == ' ' || at() == '\t' || at() == '\n') ++i_; }
    [[nodiscard]] static bool letter(char c) noexcept { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || (static_cast<unsigned char>(c) & 0x80) != 0; }

    void close() {
        const int g = open_.back();
        open_.pop_back();
        for (const int n : c_.subs[g].met)
            if (c_.nodes[n].group < 0) c_.nodes[n].group = g;
        if (!open_.empty()) {
            auto& up = c_.subs[open_.back()].met;
            up.insert(up.end(), c_.subs[g].met.begin(), c_.subs[g].met.end());
        }
    }

    void line(const Line& l) {
        s_ = l.text, i_ = 0, bad_ = false;
        if (skipping_) {   // accDescr { ... }
            skipping_ = s_.find('}') == std::string_view::npos;
            return;
        }
        while (i_ < s_.size() && !full_) {
            blank();
            if (at() == ';') { ++i_; continue; }
            if (i_ >= s_.size() || here("%%")) break;
            statement();
            blank();
            if (bad_ || (i_ < s_.size() && at() != ';')) {
                if (here("%%")) break;
                p_.at(l);
                return;
            }
        }
    }

    /// The rest of the statement, to the `;` that is not in quotes nor ends an entity.
    [[nodiscard]] std::string_view rest() {
        blank();
        const std::size_t from = i_;
        bool quoted = false;
        for (; i_ < s_.size(); ++i_) {
            if (s_[i_] == '"') quoted = !quoted;
            if (s_[i_] == ';' && !quoted) {
                std::size_t k = i_;
                while (k > from && std::isalnum(static_cast<unsigned char>(s_[k - 1]))) --k;
                if (k > from && k < i_ && s_[k - 1] == '#' && (k < 2 || s_[k - 2] != ':')) continue;
                break;
            }
        }
        return trim(s_.substr(from, i_ - from));
    }

    [[nodiscard]] bool word(std::string_view w) {
        if (!here(w)) return false;
        const char n = at(w.size());
        if (n != '\0' && n != ' ' && n != '\t' && n != ';' && n != '\n') return false;
        // "end --> x": a box may have a keyword's name
        std::size_t k = i_ + w.size();
        while (k < s_.size() && (s_[k] == ' ' || s_[k] == '\t')) ++k;
        const auto next = s_.substr(k);
        if (next.starts_with("--") || next.starts_with("==") || next.starts_with("-.")) return false;
        i_ += w.size();
        return true;
    }

    void statement() {
        if (word("subgraph")) return subgraph(rest());
        if (word("end")) {
            if (open_.empty()) bad_ = true;
            else close();
            return;
        }
        if (word("direction")) {
            const auto d = direction(rest());
            if (!d) bad_ = true;
            else if (open_.empty()) c_.dir = *d;
            else c_.subs[open_.back()].dir = d;
            return;
        }
        if (word("classDef")) {
            const auto r = rest();
            const auto n = r.find_first_of(" \t");
            if (n == std::string_view::npos) { bad_ = true; return; }
            for (const auto& name : split(r.substr(0, n), ',')) c_.classes[name].read(r.substr(n));
            return;
        }
        if (word("class")) {
            const auto r = rest();
            const auto n = r.find_last_of(" \t");
            if (n == std::string_view::npos) { bad_ = true; return; }
            const std::string cls(trim(r.substr(n)));
            for (const auto& id : split(r.substr(0, n), ',')) {
                bool sub = false;
                for (Sub& g : c_.subs) if (g.id == id) g.classes.push_back(cls), sub = true;
                if (!sub) if (const int v = node(id); v >= 0) c_.nodes[v].classes.push_back(cls);
            }
            return;
        }
        if (word("style")) {
            const auto r = rest();
            const auto n = r.find_first_of(" \t");
            if (n == std::string_view::npos) { bad_ = true; return; }
            for (const auto& id : split(r.substr(0, n), ',')) {
                bool sub = false;
                for (Sub& g : c_.subs) if (g.id == id) g.own.read(r.substr(n)), sub = true;
                if (!sub) if (const int v = node(id); v >= 0) c_.nodes[v].own.read(r.substr(n));
            }
            return;
        }
        if (word("linkStyle")) {
            const auto r = rest();
            const auto n = r.find_first_of(" \t");
            if (n == std::string_view::npos) { bad_ = true; return; }
            for (const auto& which : split(r.substr(0, n), ',')) {
                if (which == "default") { c_.every_link.read(r.substr(n)); continue; }
                const auto k = number(which);
                if (k && *k >= 0 && *k < len(c_.links)) c_.links[static_cast<std::size_t>(*k)].own.read(r.substr(n));
                else bad_ = true;
            }
            return;
        }
        if (word("click") || word("href") || word("accTitle:") || word("accDescr:")) { (void)rest(); return; }
        if (here("accTitle") || here("accDescr")) {
            skipping_ = s_.find('{') != std::string_view::npos && s_.find('}') == std::string_view::npos;
            i_ = s_.size();
            return;
        }
        chain();
    }

    void subgraph(std::string_view r) {
        if (len(c_.subs) >= kMostGroups) { full_ = true; return; }
        Sub g;
        const auto open = r.find('[');
        if (open != std::string_view::npos && r.front() != '"') {
            g.id = std::string(trim(r.substr(0, open)));
            auto t = r.substr(open + 1);
            if (const auto e = t.rfind(']'); e != std::string_view::npos) t = t.substr(0, e);
            g.title = unquote(t);
            if (g.id.empty()) g.id = g.title;
        } else {
            g.id = g.title = unquote(r);
            if (const auto cls = g.id.find(":::"); cls != std::string::npos) {
                g.classes.push_back(g.id.substr(cls + 3));
                g.id = g.title = std::string(trim(std::string_view(g.id).substr(0, cls)));
            }
        }
        g.parent = open_.empty() ? -1 : open_.back();
        open_.push_back(len(c_.subs));
        c_.subs.push_back(std::move(g));
    }

    int node(std::string_view id) {
        id = trim(id);
        if (id.empty()) return -1;
        int v = -1;
        if (const auto it = c_.by_id.find(id); it != c_.by_id.end()) v = it->second;
        else {
            if (len(c_.nodes) >= kMostNodes) { full_ = true; return -1; }
            v = len(c_.nodes);
            c_.by_id.emplace(std::string(id), v);
            c_.nodes.push_back({.id = std::string(id), .text = std::string(id)});
        }
        return v;
    }

    [[nodiscard]] std::string_view name() {
        const std::size_t from = i_;
        while (i_ < s_.size()) {
            const char c = at(), n = at(1);
            const bool ok = letter(c) || (c == '-' && i_ > from && (letter(n) || n == ':')) || (c == '.' && n != '-' && n != '.')
                         || (c == ':' && !here(":::") && letter(n)) || (c == '=' && n != '=' && letter(n)) || std::string_view("*+'!?$%#/\\").find(c) != std::string_view::npos;
            if (!ok) break;
            ++i_;
        }
        return s_.substr(from, i_ - from);
    }

    /// The text of a shape, up to one of its ends; which of them, or -1 when it is still open.
    [[nodiscard]] int inside(std::initializer_list<std::string_view> ends, std::string& text) {
        const std::size_t from = i_;
        bool quoted = false;
        for (; i_ < s_.size(); ++i_) {
            if (at() == '"') quoted = !quoted;
            if (quoted) continue;
            int k = 0;
            for (const auto e : ends) {
                if (here(e)) {
                    text = unquote(s_.substr(from, i_ - from));
                    i_ += e.size();
                    return k;
                }
                ++k;
            }
        }
        text = unquote(s_.substr(from));
        return -1;
    }

    void shape(Node& n) {
        struct Pair { std::string_view open, close; Shape shape; };
        constexpr auto kPairs = std::to_array<Pair>({{"(((", ")))", Shape::circle2}, {"((", "))", Shape::circle}, {"([", "])", Shape::stadium}, {"(-", "-)", Shape::ellipse},
                                                     {"[[", "]]", Shape::sub}, {"[(", ")]", Shape::cylinder}, {"{{", "}}", Shape::hexagon}, {"{", "}", Shape::diamond}, {"(", ")", Shape::round}, {">", "]", Shape::flag}});
        std::string text;
        if (here("[/") || here("[\\")) {
            const bool slash = at(1) == '/';
            const std::size_t back = i_;
            i_ += 2;
            const int end = inside({"/]", "\\]"}, text);
            if (end >= 0) {
                n.shape = slash ? (end == 0 ? Shape::lean_right : Shape::trap) : (end == 0 ? Shape::trap_flip : Shape::lean_left);
                n.text = text, n.labelled = true;
                return;
            }
            i_ = back;   // [/usr/bin]: a path, not a shape
        }
        for (const auto& p : kPairs) {
            if (!here(p.open)) continue;
            i_ += p.open.size();
            if (inside({p.close}, text) < 0) bad_ = true;
            n.shape = p.shape, n.text = text, n.labelled = true;
            return;
        }
        if (at() == '[') {
            ++i_;
            if (inside({"]"}, text) < 0) bad_ = true;
            n.shape = Shape::rect, n.text = text, n.labelled = true;
        }
    }

    void props(Node& n) {   // @{ shape: cyl, label: "..." }
        i_ += 2;
        std::string body;
        const std::size_t from = i_;
        bool quoted = false;
        while (i_ < s_.size() && (quoted || at() != '}')) quoted ^= at() == '"', ++i_;
        if (i_ >= s_.size()) bad_ = true;
        body = std::string(s_.substr(from, i_ - from));
        if (i_ < s_.size()) ++i_;
        quoted = false;
        for (char& c : body) {
            if (c == '"') quoted = !quoted;
            if (c == '\n' && !quoted) c = ',';
        }
        for (const auto& f : split(body, ',')) {
            const auto colon = f.find(':');
            if (colon == std::string::npos) continue;
            const auto k = trim(std::string_view(f).substr(0, colon));
            const std::string v = unquote(std::string_view(f).substr(colon + 1));
            if (k == "shape") n.shape = shape_named(v);
            else if (k == "label") n.text = v, n.labelled = true;
        }
    }

    [[nodiscard]] int one_node() {
        blank();
        const auto id = name();
        const int v = node(id);
        if (v < 0) { bad_ = true; return -1; }
        if (!open_.empty()) c_.subs[open_.back()].met.push_back(v);
        const std::size_t back = i_;
        blank();
        if (at() != '[' && at() != '(' && at() != '{') i_ = back;
        shape(c_.nodes[v]);
        while (!bad_) {
            if (here("@{")) props(c_.nodes[v]);
            else if (here(":::")) {
                i_ += 3;
                const std::size_t from = i_;
                while (letter(at()) || (at() == '-' && letter(at(1)))) ++i_;
                c_.nodes[v].classes.emplace_back(s_.substr(from, i_ - from));
            } else break;
        }
        return v;
    }

    [[nodiscard]] std::vector<int> some_nodes() {
        std::vector<int> out;
        while (!bad_ && !full_) {
            if (const int v = one_node(); v >= 0) out.push_back(v);
            blank();
            if (at() != '&') break;
            ++i_;
        }
        return out;
    }

    [[nodiscard]] static Mark head(char c) noexcept { return c == '>' || c == '<' ? Mark::arrow : c == 'x' ? Mark::cross : c == 'o' ? Mark::circle : Mark::none; }

    /// The end of a line at `k`: "-->", "---", "==x", ".->"; how long it is, and `k` past it.
    [[nodiscard]] bool link_end(std::size_t& k, Kind kind, Link& l) const {
        const auto c = [&](std::size_t j) { return j < s_.size() ? s_[j] : '\0'; };
        std::size_t j = k;
        if (kind == Kind::dotted) {
            if (c(j) == '-') ++j;
            const std::size_t dots = j;
            while (c(j) == '.') ++j;
            if (j == dots || c(j) != '-') return false;
            l.length = static_cast<int>(std::min<std::size_t>(j - dots, 12));
            ++j;
            if ((l.b = head(c(j))) != Mark::none && c(j) != '<') ++j;
            else l.b = Mark::none;
            k = j;
            return true;
        }
        const char dash = kind == Kind::thick ? '=' : '-';
        while (c(j) == dash) ++j;
        const std::size_t n = j - k;
        const Mark m = c(j) == '<' ? Mark::none : head(c(j));
        if (n < 2 || (m == Mark::none && n < 3)) return false;
        l.b = m;
        l.length = static_cast<int>(std::min<std::size_t>(n - (m == Mark::none ? 2 : 1), 12));
        k = j + (m == Mark::none ? 0 : 1);
        return true;
    }

    [[nodiscard]] bool link(Link& l) {
        blank();
        const std::size_t back = i_;
        // an edge's own name: e1@-->
        if (letter(at())) {
            std::size_t k = i_;
            while (k < s_.size() && letter(s_[k])) ++k;
            if (k + 1 < s_.size() && s_[k] == '@' && std::string_view("-=<~xo").find(s_[k + 1]) != std::string_view::npos) i_ = k + 1;
        }
        if (here("~~~")) {
            while (at() == '~') ++i_;
            l.kind = Kind::hidden;
            return true;
        }
        if ((at() == '<' || at() == 'x' || at() == 'o') && (at(1) == '-' || at(1) == '=')) l.a = head(at()), ++i_;
        l.kind = at() == '=' ? Kind::thick : at() == '-' && at(1) == '.' ? Kind::dotted : Kind::solid;
        if (!link_end(i_, l.kind, l)) {
            if (!here("--") && !here("==") && !here("-.")) { i_ = back; return false; }
            i_ += 2;
            // -- its text -->
            const std::size_t from = i_;
            bool quoted = false, found = false;
            for (; i_ < s_.size(); ++i_) {
                if (at() == '"') quoted = !quoted;
                if (quoted) continue;
                const std::size_t end = i_;
                if (at() != ' ' && link_end(i_, l.kind, l)) { l.text = unquote(s_.substr(from, end - from)); found = true; break; }
            }
            if (!found) { i_ = s_.size(); return false; }
        }
        blank();
        if (at() == '|') {
            ++i_;
            const auto e = s_.find('|', i_);
            if (e == std::string_view::npos) { i_ = s_.size(); return false; }
            l.text = unquote(s_.substr(i_, e - i_));
            i_ = e + 1;
        }
        return true;
    }

    void chain() {
        auto from = some_nodes();
        while (!bad_ && !full_) {
            blank();
            if (i_ >= s_.size() || at() == ';' || here("%%")) return;
            Link l;
            // e1@{ animate: true }: about a line, not a box
            if (!link(l)) { bad_ = true; return; }
            const auto to = some_nodes();
            for (const int a : from)
                for (const int b : to) {
                    if (len(c_.links) >= kMostEdges) { full_ = true; return; }
                    l.from = a, l.to = b;
                    c_.links.push_back(l);
                }
            from = to;
        }
    }
};

// ── shapes ──────────────────────────────────────────────────────────────────

/// Points round an ellipse's arc, by angle (0 right, clockwise as y goes down).
void arc(std::vector<Pt>& out, Pt c, double rx, double ry, double from, double to, int n = 12) {
    for (int i = 0; i <= n; ++i) {
        const double a = from + (to - from) * i / n;
        out.push_back({c.x + rx * std::cos(a), c.y + ry * std::sin(a)});
    }
}

void size(const Node& n, LayNode& at, double px, bool across) {
    const double tw = n.label.w, th = std::max(n.label.h, px * 1.4), k = px / 14;
    double w = std::max(tw + 32 * k, 44 * k), h = th + 20 * k;
    const auto poly = [&](std::vector<Pt> p) { at.outline = std::move(p); };
    switch (n.shape) {
        case Shape::stadium: {
            w = std::max(tw + h * 0.9, h * 1.3);
            const double r = h / 2;
            arc(at.outline, {w / 2 - r, 0}, r, r, -kPi / 2, kPi / 2), arc(at.outline, {-w / 2 + r, 0}, r, r, kPi / 2, kPi * 1.5);
            break;
        }
        case Shape::sub: case Shape::lined: w += 14 * k; break;
        case Shape::disk:
        case Shape::cylinder: {
            const double ry = std::min(4 + w * 0.045, 11 * k);
            h = th + 14 * k + 3 * ry;
            arc(at.outline, {0, -h / 2 + ry}, w / 2, ry, -kPi, 0), arc(at.outline, {0, h / 2 - ry}, w / 2, ry, 0, kPi);
            break;
        }
        case Shape::lying: {
            const double rx = 9 * k;
            w = tw + 26 * k + 3 * rx;
            arc(at.outline, {w / 2 - rx, 0}, rx, h / 2, -kPi / 2, kPi / 2), arc(at.outline, {-w / 2 + rx, 0}, rx, h / 2, kPi / 2, kPi * 1.5);
            break;
        }
        case Shape::circle:
        case Shape::circle2: {
            w = h = std::max(std::hypot(tw, th) + (n.shape == Shape::circle2 ? 24 : 14) * k, 40 * k);
            arc(at.outline, {}, w / 2, h / 2, 0, 2 * kPi, 40);
            break;
        }
        case Shape::ellipse: w = tw * 1.25 + 34 * k, h = th * 1.3 + 20 * k, arc(at.outline, {}, w / 2, h / 2, 0, 2 * kPi, 40); break;
        case Shape::cloud: w = tw * 1.2 + 44 * k, h = th * 1.3 + 32 * k, arc(at.outline, {}, w / 2 - 3, h / 2 - 3, 0, 2 * kPi, 40); break;
        case Shape::diamond: {
            h = th * 1.75 + 30 * k;
            w = std::max((tw + 12 * k) / (1 - th / h), h * 1.15);
            poly({{0, -h / 2}, {w / 2, 0}, {0, h / 2}, {-w / 2, 0}});
            break;
        }
        case Shape::hexagon: {
            const double c = h * 0.32;
            w = tw + 24 * k + 2 * c;
            poly({{-w / 2 + c, -h / 2}, {w / 2 - c, -h / 2}, {w / 2, 0}, {w / 2 - c, h / 2}, {-w / 2 + c, h / 2}, {-w / 2, 0}});
            break;
        }
        case Shape::lean_right: case Shape::lean_left: case Shape::trap: case Shape::trap_flip: {
            const double c = h * 0.36;
            w = tw + 20 * k + 2 * c;
            const bool tl = n.shape == Shape::lean_right || n.shape == Shape::trap, tr = n.shape == Shape::lean_left || n.shape == Shape::trap;
            const bool bl = n.shape == Shape::lean_left || n.shape == Shape::trap_flip, br = n.shape == Shape::lean_right || n.shape == Shape::trap_flip;
            poly({{-w / 2 + (tl ? c : 0), -h / 2}, {w / 2 - (tr ? c : 0), -h / 2}, {w / 2 - (br ? c : 0), h / 2}, {-w / 2 + (bl ? c : 0), h / 2}});
            break;
        }
        case Shape::flag: w = tw + 26 * k + h * 0.35, poly({{-w / 2, -h / 2}, {w / 2, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}, {-w / 2 + h * 0.35, 0}}); break;
        case Shape::text: w = tw + 12 * k, h = th + 8 * k; break;
        case Shape::doc: h += 10 * k; break;
        case Shape::docs: h += 18 * k, w += 8 * k; break;
        case Shape::stack: h += 8 * k, w += 8 * k; break;
        case Shape::delay: {
            w = tw + 24 * k + h / 2;
            poly({{-w / 2, h / 2}, {-w / 2, -h / 2}});
            arc(at.outline, {w / 2 - h / 2, 0}, h / 2, h / 2, -kPi / 2, kPi / 2);
            break;
        }
        case Shape::display: {
            w = tw + 34 * k + h * 0.6;
            poly({{-w / 2 + h * 0.3, h / 2}, {-w / 2, 0}, {-w / 2 + h * 0.3, -h / 2}});
            arc(at.outline, {w / 2 - h * 0.3, 0}, h * 0.3, h / 2, -kPi / 2, kPi / 2);
            break;
        }
        case Shape::card: poly({{-w / 2 + 11 * k, -h / 2}, {w / 2, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}, {-w / 2, -h / 2 + 11 * k}}); break;
        case Shape::note: w += 6 * k; break;
        case Shape::tagged: h += 6 * k; break;
        case Shape::bar: w = across ? 7 * k : 76 * k, h = across ? 76 * k : 7 * k; break;
        case Shape::dot: w = h = 15 * k, arc(at.outline, {}, w / 2, h / 2, 0, 2 * kPi, 24); break;
        case Shape::stop: w = h = 22 * k, arc(at.outline, {}, w / 2, h / 2, 0, 2 * kPi, 24); break;
        case Shape::triangle: w = tw * 1.3 + 50 * k, h = th * 1.8 + 34 * k, poly({{0, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}}); break;
        case Shape::triangle_flip: w = tw * 1.3 + 50 * k, h = th * 1.8 + 34 * k, poly({{-w / 2, -h / 2}, {w / 2, -h / 2}, {0, h / 2}}); break;
        case Shape::hourglass: w = h = 34 * k, poly({{-w / 2, -h / 2}, {w / 2, -h / 2}, {-w / 2, h / 2}, {w / 2, h / 2}}); break;
        case Shape::bolt: w = 28 * k, h = 42 * k; break;
        case Shape::sloped: h += 10 * k, poly({{-w / 2, -h / 2 + 12 * k}, {w / 2, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}}); break;
        case Shape::window: w += 12 * k, h += 10 * k; break;
        case Shape::divided: h += 12 * k; break;
        case Shape::rect: case Shape::round: break;
    }
    at.w = w, at.h = h;
}

void draw(Canvas& c, const Node& n, const LayNode& at, const Css& css) {
    const FigureStyle& st = c.st;
    const double k = st.px / 14;
    const Box b = at.box();
    const auto [fill, line, ink, width, dash] = look_of(css, st);
    Paint p{.fill = fill, .stroke = line, .width = width, .dash = dash};
    const Paint thin{.stroke = line, .width = p.width, .dash = css.dash};
    std::vector<Pt> out;
    for (const Pt& q : at.outline) out.push_back({at.at.x + q.x, at.at.y + q.y});
    Pt text = at.at;
    c.on(Canvas::nodes);
    // a document's lower edge
    const auto wave = [&](const Box& o) {
        const double a = 6 * k;
        Path d;
        d.move({o.x, o.y}).to({o.right(), o.y}).to({o.right(), o.bottom() - a}).curve({o.right() - o.w * 0.25, o.bottom() - 3 * a}, {o.x + o.w * 0.3, o.bottom() + 1.6 * a}, {o.x, o.bottom() - a}).close();
        c.path(d.d(), p, o);
    };
    switch (n.shape) {
        case Shape::rect: c.rect(b, 4, p); break;
        case Shape::round: c.rect(b, 11 * k, p); break;
        case Shape::stadium: c.rect(b, b.h / 2, p); break;
        case Shape::sub: c.rect(b, 4, p), c.line({b.x + 7 * k, b.y}, {b.x + 7 * k, b.bottom()}, thin), c.line({b.right() - 7 * k, b.y}, {b.right() - 7 * k, b.bottom()}, thin); break;
        case Shape::lined: c.rect(b, 4, p), c.line({b.x + 8 * k, b.y}, {b.x + 8 * k, b.bottom()}, thin), text.x += 4 * k; break;
        case Shape::disk:
        case Shape::cylinder: {
            const double ry = std::min(4 + b.w * 0.045, 11 * k), rx = b.w / 2;
            Path d;
            d.move({b.x, b.y + ry}).arc(rx, ry, false, true, {b.right(), b.y + ry}).to({b.right(), b.bottom() - ry}).arc(rx, ry, false, true, {b.x, b.bottom() - ry}).close();
            c.path(d.d(), p, b);
            Path lid;
            lid.move({b.x, b.y + ry}).arc(rx, ry, false, false, {b.right(), b.y + ry});
            if (n.shape == Shape::disk) lid.move({b.x, b.y + ry + 5}).arc(rx, ry, false, false, {b.right(), b.y + ry + 5});
            c.path(lid.d(), thin, b);
            text.y += ry * 0.5 + (n.shape == Shape::disk ? 2 : 0);
            break;
        }
        case Shape::lying: {
            const double rx = 9 * k;
            Path d;
            d.move({b.right() - rx, b.y}).arc(rx, b.h / 2, false, true, {b.right() - rx, b.bottom()}).to({b.x + rx, b.bottom()}).arc(rx, b.h / 2, false, true, {b.x + rx, b.y}).close();
            c.path(d.d(), p, b);
            Path lid;
            lid.move({b.right() - rx, b.y}).arc(rx, b.h / 2, false, false, {b.right() - rx, b.bottom()});
            c.path(lid.d(), thin, b);
            text.x -= rx * 0.5;
            break;
        }
        case Shape::circle: c.circle(at.at, b.w / 2, p); break;
        case Shape::circle2: c.circle(at.at, b.w / 2, p), c.circle(at.at, b.w / 2 - 4 * k, thin); break;
        case Shape::ellipse: {
            Path d;
            d.move({b.x, b.cy()}).arc(b.w / 2, b.h / 2, false, true, {b.right(), b.cy()}).arc(b.w / 2, b.h / 2, false, true, {b.x, b.cy()}).close();
            c.path(d.d(), p, b);
            break;
        }
        case Shape::cloud: {
            Path d;
            constexpr int kPuffs = 9;
            const auto on = [&](int i) { const double a = 2 * kPi * i / kPuffs - kPi / 2; return Pt{b.cx() + (b.w / 2 - 6 * k) * std::cos(a), b.cy() + (b.h / 2 - 6 * k) * std::sin(a)}; };
            d.move(on(0));
            for (int i = 1; i <= kPuffs; ++i) {
                const Pt q = on(i - 1), r = on(i);
                const double s = std::hypot(q.x - r.x, q.y - r.y) * 0.56;
                d.arc(s, s, false, true, r);
            }
            d.close();
            c.path(d.d(), p, b);
            break;
        }
        case Shape::diamond: case Shape::hexagon: case Shape::lean_right: case Shape::lean_left: case Shape::trap: case Shape::trap_flip: case Shape::card: case Shape::sloped:
            c.poly(out, p);
            if (n.shape == Shape::sloped) text.y += 5 * k;
            break;
        case Shape::triangle: case Shape::triangle_flip: c.poly(out, p), text.y += b.h * (n.shape == Shape::triangle ? 0.17 : -0.17); break;
        case Shape::flag: c.poly(out, p), text.x += b.h * 0.17; break;
        case Shape::delay: {
            Path d;
            d.move({b.x, b.y}).to({b.right() - b.h / 2, b.y}).arc(b.h / 2, b.h / 2, false, true, {b.right() - b.h / 2, b.bottom()}).to({b.x, b.bottom()}).close();
            c.path(d.d(), p, b);
            text.x -= b.h * 0.12;
            break;
        }
        case Shape::display: {
            const double e = b.h * 0.3;
            Path d;
            d.move({b.x + e, b.y}).to({b.right() - e, b.y}).arc(e, b.h / 2, false, true, {b.right() - e, b.bottom()}).to({b.x + e, b.bottom()}).to({b.x, b.cy()}).close();
            c.path(d.d(), p, b);
            break;
        }
        case Shape::text: break;
        case Shape::doc: wave(b), text.y -= 4 * k; break;
        case Shape::docs:
            for (int i = 2; i >= 0; --i) wave({b.x + i * 4 * k, b.y + (2 - i) * 4 * k, b.w - 8 * k, b.h - 8 * k});
            text.x -= 4 * k;
            break;
        case Shape::stack:
            for (int i = 2; i >= 0; --i) c.rect({b.x + i * 4 * k, b.y + (2 - i) * 4 * k, b.w - 8 * k, b.h - 8 * k}, 3, p);
            text.x -= 4 * k, text.y += 4 * k;
            break;
        case Shape::note: {
            const double f = 9 * k;
            c.poly({{b.x, b.y}, {b.right() - f, b.y}, {b.right(), b.y + f}, {b.right(), b.bottom()}, {b.x, b.bottom()}}, p);
            c.poly({{b.right() - f, b.y}, {b.right() - f, b.y + f}, {b.right(), b.y + f}}, thin, false);
            break;
        }
        case Shape::tagged: c.rect(b, 4, p), c.line({b.right() - 12 * k, b.bottom()}, {b.right(), b.bottom() - 12 * k}, thin), text.y -= 2 * k; break;
        case Shape::bar: p.fill = css.fill.empty() ? c.edge_ink : css.fill, p.stroke = p.fill, c.rect(b, 3, p); return;
        case Shape::dot: p.fill = css.fill.empty() ? c.edge_ink : css.fill, p.stroke = p.fill, c.circle(at.at, b.w / 2, p); return;
        case Shape::stop: p.fill = st.ground, p.stroke = c.edge_ink, c.circle(at.at, b.w / 2, p), c.circle(at.at, b.w / 2 - 5 * k, {.fill = c.edge_ink}); return;
        case Shape::hourglass: c.poly({{b.x, b.y}, {b.right(), b.y}, {b.x, b.bottom()}, {b.right(), b.bottom()}}, p); return;
        case Shape::bolt: c.poly({{b.x + b.w * 0.65, b.y}, {b.x, b.y + b.h * 0.56}, {b.x + b.w * 0.48, b.y + b.h * 0.5}, {b.x + b.w * 0.35, b.bottom()}, {b.right(), b.y + b.h * 0.42}, {b.x + b.w * 0.52, b.y + b.h * 0.48}}, p); return;
        case Shape::window: c.rect(b, 4, p), c.line({b.x, b.y + 8 * k}, {b.right(), b.y + 8 * k}, thin), c.line({b.x + 8 * k, b.y}, {b.x + 8 * k, b.bottom()}, thin), text.x += 4 * k, text.y += 4 * k; break;
        case Shape::divided: c.rect(b, 4, p), c.line({b.x, b.y + 11 * k}, {b.right(), b.y + 11 * k}, thin), text.y += 5 * k; break;
    }
    c.text(text, n.label, ink, Anchor::middle, css.bold, css.italic);
}

} // namespace

Label group_title(const FigureStyle& st, std::string_view text, LayGroup& g) {
    Label l = label(st, text, st.px * 0.93, st.px * 26, true);
    g.title_w = l.w;
    g.title_h = l.empty() ? 0 : l.h + 2;
    return l;
}

void draw_group(Canvas& c, const Graph& g, int group, const Label& title, const Css& css) {
    const LayGroup& lg = g.groups[group];
    int depth = 0;
    for (int p = lg.parent; p >= 0; p = g.groups[p].parent) ++depth;
    const std::string fill = !css.fill.empty() ? css.fill : mix(c.st.ground, c.st.accent, std::min(0.05 + 0.035 * depth, 0.2));
    c.on(Canvas::groups).rect(lg.box, 8, {.fill = fill, .stroke = css.stroke.empty() ? c.group_line : css.stroke, .width = css.width > 0 ? css.width : 1, .dash = css.dash});
    if (fill != "none") c.grounds.emplace_back(lg.box, fill);
    const std::string under = fill == "none" ? c.st.ground : fill, dim = mix(c.st.dim, c.st.ink, 0.35);
    const std::string ink = !css.color.empty() && css.color != "none" && contrast(css.color, under) >= 2.2 ? css.color : contrast(dim, under) >= 4 ? dim : ink_on(under, c.st);
    const Pt at = title_place(g, group);
    c.on(Canvas::over).text(at, title, ink, Anchor::start);
}

BoxLook look_of(const Css& css, const FigureStyle& st) {
    BoxLook l{.width = css.width > 0 ? css.width : 1.2, .dash = css.dash};
    l.fill = css.fill.empty() ? st.fill : css.fill;
    const std::string under = l.fill == "none" ? st.ground : l.fill;
    l.line = !css.stroke.empty() ? css.stroke : css.fill.empty() || css.fill == "none" ? st.line : mix(css.fill, ink_on(css.fill, st), 0.35);
    // the text's own colour, unless it can't be read there
    l.ink = css.color.empty() || css.color == "none" || contrast(css.color, under) < 2.2 ? ink_on(under, st) : css.color;
    return l;
}

bool Styles::read(std::string_view line, bool class_word) {
    const auto two = [](std::string_view r, bool at_last) {   // names, and what is said of them
        r = trim(r);
        if (r.starts_with('"')) if (const auto e = r.find('"', 1); e != std::string_view::npos) return std::pair{r.substr(1, e - 1), trim(r.substr(e + 1))};
        const auto n = at_last ? r.find_last_of(" \t") : r.find_first_of(" \t");
        return n == std::string_view::npos ? std::pair{r, std::string_view{}} : std::pair{trim(r.substr(0, n)), trim(r.substr(n))};
    };
    while (line.ends_with(';')) line = trim(line.substr(0, line.size() - 1));
    if (const auto r = after_word(line, "classDef")) {
        const auto [names, props] = two(*r, false);
        for (const auto& n : split(names, ',')) classes[n].read(props);
        return true;
    }
    if (const auto r = after_word(line, "style")) {
        const auto [names, props] = two(*r, false);
        for (const auto& n : split(names, ',')) own[n].read(props);
        return true;
    }
    auto r = after_word(line, "cssClass");
    if (!r && class_word) r = after_word(line, "class");
    if (!r) return false;
    const auto [names, cls] = two(*r, true);
    if (!cls.empty()) for (const auto& n : split(names, ',')) worn[n].emplace_back(cls);
    return true;
}

std::string Styles::take(std::string_view id) {
    const auto at = id.find(":::");
    if (at == std::string_view::npos) return std::string(trim(id));
    std::string name(trim(id.substr(0, at)));
    for (const auto& cls : split(id.substr(at + 3), ',')) worn[name].push_back(cls);
    return name;
}

Css Styles::of(std::string_view id, bool node) const {
    Css css;
    const auto add = [&](std::string_view name) { if (const auto it = classes.find(name); it != classes.end()) css.over(it->second); };
    if (node) add("default");
    if (const auto it = worn.find(id); it != worn.end()) for (const auto& c : it->second) add(c);
    if (const auto it = own.find(id); it != own.end()) css.over(it->second);
    return css;
}

bool says_nothing(std::string_view line) noexcept {
    for (const std::string_view w : {"click", "href", "link", "callback", "hide", "scale", "title", "accTitle", "accTitle:", "accDescr", "accDescr:"})
        if (after_word(line, w)) {
            // but a box may have such a name
            const auto r = trim(line.substr(w.size()));
            return !r.starts_with("--") && !r.starts_with("<") && !r.starts_with(":") && !r.starts_with("|") && !r.starts_with("..");
        }
    return false;
}

std::size_t skip_description(const std::vector<Line>& ls, std::size_t i) noexcept {
    if (!ls[i].text.starts_with("accDescr") || ls[i].text.find('{') == std::string::npos) return i;
    for (std::size_t k = i; k < ls.size(); ++k)
        if (ls[k].text.find('}') != std::string::npos) return k;
    return i;
}

Label note_label(const FigureStyle& st, std::string_view text) { return label(st, text, st.px * 0.9, st.px * 15); }
Beside note_size(const Label& l, bool after) { return {.w = std::max(l.w, 8.0) + 22, .h = std::max(l.h, l.px * 1.4) + 14, .after = after}; }

void draw_note(Canvas& c, const Box& b, const Label& l) {
    const std::string fill = mix(c.st.ground, c.st.tones[2], 0.13), line = mix(c.st.ground, c.st.tones[2], 0.5);
    const double f = 9;
    c.on(Canvas::nodes).poly({{b.x, b.y}, {b.right() - f, b.y}, {b.right(), b.y + f}, {b.right(), b.bottom()}, {b.x, b.bottom()}}, {.fill = fill, .stroke = line, .width = 1});
    c.poly({{b.right() - f, b.y}, {b.right() - f, b.y + f}, {b.right(), b.y + f}}, {.stroke = line, .width = 1}, false);
    c.text({b.cx(), b.cy()}, l, ink_on(fill, c.st));
}

Stroke note_line(const Canvas& c) { return {.colour = mix(c.st.ground, c.st.tones[2], 0.6), .width = 1.2, .dash = "3 3"}; }

void draw_beside(Canvas& c, const LayNode& n, const std::vector<Label>& notes) {
    const Box b = n.box();
    const Stroke pen = note_line(c);
    for (std::size_t i = 0; i < n.beside.size() && i < notes.size(); ++i) {
        const Box& o = n.beside[i].box;
        Pt from{std::clamp(o.cx(), b.x, b.right()), std::clamp(o.cy(), b.y, b.bottom())};
        c.on(Canvas::edges).line(from, {std::clamp(from.x, o.x, o.right()), std::clamp(from.y, o.y, o.bottom())}, {.stroke = pen.colour, .width = pen.width, .dash = pen.dash});
        draw_note(c, o, notes[i]);
    }
}

/// What a box is in letters.
Sketch::Shape in_letters(Shape s) {
    using S = Sketch::Shape;
    switch (s) {
        case Shape::round: case Shape::stadium: case Shape::circle: case Shape::circle2: case Shape::ellipse: return S::round;
        case Shape::diamond: case Shape::hexagon: return S::decision;
        case Shape::sub: return S::twice;
        case Shape::cylinder: return S::drum;
        default: return S::box;
    }
}

Figure draw_flow(const Source& s, const FigureStyle& st, Sketch* said) {
    Chart c;
    Problem problem;
    const Reader reader(s, c, problem);
    if (reader.full()) return failed("This diagram is too large to draw");

    // a box named as a subgraph is the subgraph
    std::map<std::string, int, std::less<>> sub_named;
    for (int i = 0; i < len(c.subs); ++i) sub_named.try_emplace(c.subs[i].id, i);
    Graph g;
    g.dir = c.dir;
    const bool across = c.dir == Dir::left || c.dir == Dir::right;
    std::vector<int> as_node(c.nodes.size(), -1), as_group(c.nodes.size(), -1), shown;
    const auto css_of = [&](const std::vector<std::string>& classes, const Css& own, bool node) {
        Css css;
        const auto add = [&](std::string_view name) { if (const auto it = c.classes.find(name); it != c.classes.end()) css.over(it->second); };
        if (node) add("default");
        for (const auto& k : classes) add(k);
        css.over(own);
        return css;
    };
    for (int i = 0; i < len(c.nodes); ++i) {
        Node& n = c.nodes[i];
        if (const auto it = sub_named.find(n.id); it != sub_named.end() && !n.labelled) {
            as_group[i] = it->second;
            for (const auto& k : n.classes) c.subs[it->second].classes.push_back(k);
            c.subs[it->second].own.over(n.own);
            continue;
        }
        n.label = label(st, n.text, st.px, st.px * 15, css_of(n.classes, n.own, true).bold);
        LayNode v;
        size(n, v, st.px, across);
        v.group = n.group;
        as_node[i] = len(g.nodes);
        shown.push_back(i);
        g.nodes.push_back(std::move(v));
    }
    std::vector<Label> titles, tags;
    for (const Sub& sub : c.subs) {
        LayGroup lg{.parent = sub.parent, .dir = sub.dir};
        titles.push_back(group_title(st, sub.title, lg));
        g.groups.push_back(lg);
    }
    for (const Link& l : c.links) {
        LayEdge e{.length = l.length};
        e.from_group = as_node[l.from] < 0, e.to_group = as_node[l.to] < 0;
        e.from = e.from_group ? as_group[l.from] : as_node[l.from];
        e.to = e.to_group ? as_group[l.to] : as_node[l.to];
        tags.push_back(l.kind == Kind::hidden ? Label{} : label(st, l.text, st.px * 0.88, st.px * 13));
        if (!tags.back().empty()) e.lw = tags.back().w + 8, e.lh = tags.back().h + 2;
        g.edges.push_back(std::move(e));
    }
    if (g.nodes.empty() && g.groups.empty()) return failed(problem.text.empty() ? "There is nothing in this diagram yet" : problem.text);
    if (said) {
        said->take(g);
        for (int i = 0; i < len(shown); ++i) {
            const Node& n = c.nodes[shown[i]];
            said->nodes[i].rows = Sketch::rows(n.label), said->nodes[i].shape = in_letters(n.shape);
        }
        for (int i = 0; i < len(c.subs); ++i) said->groups[i].title = plain(c.subs[i].title);
        for (int i = 0; i < len(c.links); ++i) {
            Sketch::Edge& e = said->edges[i];
            e.text = Sketch::lines(tags[i]), e.a = c.links[i].a, e.b = c.links[i].b, e.pen = static_cast<Sketch::Pen>(c.links[i].kind);
        }
        Figure f;
        f.error = problem.text;
        return f;
    }
    if (!lay_out(g)) return failed("This diagram is too large to draw");

    Canvas cv(st);
    for (int i = 0; i < len(g.groups); ++i) draw_group(cv, g, i, titles[i], css_of(c.subs[i].classes, c.subs[i].own, false));
    for (int i = 0; i < len(c.links); ++i) {
        const Link& l = c.links[i];
        const LayEdge& e = g.edges[i];
        if (l.kind == Kind::hidden || e.curve.empty()) continue;
        Css css = c.every_link;
        css.over(l.own);
        const Stroke pen{.colour = css.stroke.empty() || css.stroke == "none" ? cv.edge_ink : css.stroke, .width = css.width > 0 ? css.width : l.kind == Kind::thick ? 2.8 : 1.4,
                         .dash = !css.dash.empty() ? css.dash : l.kind == Kind::dotted ? "3 4" : "", .from = l.a, .to = l.b};
        cv.on(Canvas::edges).edge(e.curve, pen);
        cv.on(Canvas::over).tag(e.label, tags[i], css.color == "none" || (!css.color.empty() && contrast(css.color, st.ground) < 2.2) ? "" : css.color);
    }
    for (int i = 0; i < len(shown); ++i) draw(cv, c.nodes[shown[i]], g.nodes[i], css_of(c.nodes[shown[i]].classes, c.nodes[shown[i]].own, true));
    Figure f = cv.finish(s.title);
    f.error = problem.text;
    return f;
}

} // namespace eemacs::core::diagram
