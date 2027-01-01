// eemacs::core — markdown_tree.hpp: lines into blocks.
//
// The specification's own way (its appendix, "Phase 1"): each line first goes
// on with the blocks still open, then opens new ones, and what is left of it
// is text for the innermost.

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

#include "markdown_tree.hpp"

#include <maya/widget/xibe/markdown/engine/cm_util.hpp>

namespace eemacs::core::markdown::tree {

namespace {

namespace cm = maya::md_detail::engine;
using K = Node::Kind;

[[nodiscard]] bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
[[nodiscard]] bool alpha(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
[[nodiscard]] bool blank(std::string_view s) noexcept { return s.find_first_not_of(" \t") == std::string_view::npos; }

/// A line being read: where in it, and at which column (a tab goes to the next
/// fourth one, and may be taken in part).
struct Line {
    std::string_view s;
    std::size_t      at = 0;
    int              col = 0, rest = 0;    // rest: columns of a tab taken in part that are left

    [[nodiscard]] bool done() const noexcept { return at >= s.size(); }
    [[nodiscard]] char peek(std::size_t n = 0) const noexcept { return at + n < s.size() ? s[at + n] : '\0'; }
    void columns(int n) {
        while (n > 0 && at < s.size()) {
            if (s[at] == '\t') {
                const int wide = rest > 0 ? rest : 4 - col % 4;
                if (wide > n) { rest = wide - n; col += n; return; }
                n -= wide;
                col += wide;
                rest = 0;
                ++at;
            } else ++at, ++col, --n;
        }
    }
    void bytes(std::size_t n) {
        while (n-- > 0 && at < s.size()) columns(s[at] == '\t' ? (rest > 0 ? rest : 4 - col % 4) : 1);
    }
    /// The columns of space from here, and where they end.
    [[nodiscard]] std::pair<int, std::size_t> space() const noexcept {
        int c = col, left = rest;
        std::size_t i = at;
        for (; i < s.size(); ++i) {
            if (s[i] == ' ') ++c;
            else if (s[i] == '\t') c += left > 0 ? left : 4 - c % 4;
            else break;
            left = 0;
        }
        return {c - col, i};
    }
    /// What is left, a tab taken in part written as the spaces it still is.
    [[nodiscard]] std::string left() const {
        std::string out(static_cast<std::size_t>(rest), ' ');
        if (at < s.size()) out += s.substr(at + (rest > 0 ? 1 : 0));
        return out;
    }
};

[[nodiscard]] bool rule(std::string_view s) noexcept {
    char mark = 0;
    int n = 0;
    for (const char c : s) {
        if (c == ' ' || c == '\t') continue;
        if (c != '-' && c != '_' && c != '*') return false;
        if (mark && c != mark) return false;
        mark = c;
        ++n;
    }
    return n >= 3;
}

/// Which of the specification's seven kinds of HTML block starts here; 0: none.
[[nodiscard]] int html_start(std::string_view s, bool in_paragraph) {
    if (s.size() < 2 || s[0] != '<') return 0;
    std::size_t i = 1;
    const bool close = s[1] == '/';
    if (s.starts_with("<!--")) return 2;
    if (s.starts_with("<?")) return 3;
    if (s.starts_with("<![CDATA[")) return 5;
    if (s[1] == '!' && s.size() > 2 && alpha(s[2])) return 4;
    if (close) ++i;
    const std::size_t from = i;
    if (i >= s.size() || !alpha(s[i])) return 0;
    while (i < s.size() && (alpha(s[i]) || digit(s[i]) || s[i] == '-')) ++i;
    const std::string name = cm::ascii_lower(s.substr(from, i - from));
    const bool ends = i >= s.size() || s[i] == ' ' || s[i] == '\t' || s[i] == '>';
    if (!close && ends && (name == "script" || name == "pre" || name == "style" || name == "textarea")) return 1;
    static constexpr std::string_view kBlocks[] = {
        "address", "article", "aside", "base", "basefont", "blockquote", "body", "caption", "center", "col", "colgroup", "dd", "details", "dialog",
        "dir", "div", "dl", "dt", "fieldset", "figcaption", "figure", "footer", "form", "frame", "frameset", "h1", "h2", "h3", "h4", "h5", "h6",
        "head", "header", "hr", "html", "iframe", "legend", "li", "link", "main", "menu", "menuitem", "nav", "noframes", "ol", "optgroup", "option",
        "p", "param", "search", "section", "summary", "table", "tbody", "td", "tfoot", "th", "thead", "title", "tr", "track", "ul"};
    if ((ends || s.substr(i).starts_with("/>")) && std::ranges::binary_search(kBlocks, std::string_view(name))) return 6;
    if (in_paragraph) return 0;
    // a whole tag of any other name, alone on its line
    const auto spaces = [&] { const auto was = i; while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i; return i > was; };
    if (!close) {
        for (bool gap = spaces(); i < s.size() && gap && (alpha(s[i]) || s[i] == '_' || s[i] == ':');) {
            while (i < s.size() && (alpha(s[i]) || digit(s[i]) || std::string_view("_.:-").contains(s[i]))) ++i;
            gap = spaces();
            if (i < s.size() && s[i] == '=') {
                ++i;
                (void)spaces();
                if (i >= s.size()) return 0;
                if (s[i] == '"' || s[i] == '\'') {
                    const auto e = s.find(s[i], i + 1);
                    if (e == std::string_view::npos) return 0;
                    i = e + 1;
                } else {
                    const auto was = i;
                    while (i < s.size() && !std::string_view(" \t\"'=<>`").contains(s[i])) ++i;
                    if (i == was) return 0;
                }
                gap = spaces();
            }
        }
        if (i < s.size() && s[i] == '/') ++i;
    } else (void)spaces();
    if (i >= s.size() || s[i] != '>') return 0;
    return blank(s.substr(i + 1)) ? 7 : 0;
}
[[nodiscard]] bool html_ends(int kind, std::string_view s) {
    switch (kind) {
        case 1: { const auto l = cm::ascii_lower(s); return l.contains("</script>") || l.contains("</pre>") || l.contains("</style>") || l.contains("</textarea>"); }
        case 2: return s.contains("-->");
        case 3: return s.contains("?>");
        case 4: return s.contains('>');
        case 5: return s.contains("]]>");
        default: return false;
    }
}

/// A table's row into its cells: `|` between them, but not `\|`.
[[nodiscard]] std::vector<std::string> cells(std::string_view s) {
    s = cm::strip(s);
    if (s.starts_with('|')) s.remove_prefix(1);
    std::vector<std::string> out(1);
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '|') out.back() += '|', ++i;
        else if (s[i] == '\\' && i + 1 < s.size()) out.back() += s[i], out.back() += s[++i];
        else if (s[i] == '|') out.emplace_back();
        else out.back() += s[i];
    }
    if (out.size() > 1 && blank(out.back()) && s.ends_with('|')) out.pop_back();
    for (auto& c : out) c = std::string(cm::strip(c));
    return out;
}
/// |:--|:-:| as its columns' sides; "" if it isn't one.
[[nodiscard]] std::string columns(std::string_view s) {
    s = cm::strip(s);
    if (s.empty() || s.find_first_not_of("|-: \t") != std::string_view::npos || !s.contains('-')) return {};
    std::string out;
    for (const auto& c : cells(s)) {
        const bool l = c.starts_with(':'), r = c.size() > 1 && c.ends_with(':');
        const auto bar = std::string_view(c).substr(l ? 1 : 0, c.size() - (l ? 1 : 0) - (r ? 1 : 0));
        if (bar.empty() || bar.find_first_not_of('-') != std::string_view::npos) return {};
        out += l && r ? 'c' : r ? 'r' : l ? 'l' : '-';
    }
    if (out.size() == 1 && !s.contains('|')) return {};
    return out;
}

[[nodiscard]] bool leaf(K k) noexcept { return k == K::paragraph || k == K::heading || k == K::code || k == K::html || k == K::rule || k == K::table || k == K::math; }
[[nodiscard]] bool takes_lines(K k) noexcept { return k == K::paragraph || k == K::code || k == K::html || k == K::table || k == K::math; }

class Reader {
public:
    explicit Reader(Options o) : opts_(o) { tree_.root = std::make_unique<Node>(); tip_ = tree_.root.get(); }

    [[nodiscard]] Tree read(std::string_view text) {
        std::string safe;
        if (text.contains('\0')) {   // (no character to have in a document: the specification's stand-in)
            for (const char c : text) if (c) safe += c; else safe += "\xEF\xBF\xBD";
            text = safe;
        }
        if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
        if (opts_.github) text = front_matter(text);
        for (std::size_t at = 0; at < text.size(); ++number_) {
            auto nl = text.find_first_of("\r\n", at);
            if (nl == std::string_view::npos) nl = text.size();
            line(text.substr(at, nl - at));
            at = nl + (text.substr(nl).starts_with("\r\n") ? 2 : 1);
        }
        while (tip_ != tree_.root.get()) close(tip_);
        tighten(*tree_.root);
        std::map<std::string, Node*> notes;
        gather(*tree_.root, notes);
        spans(*tree_.root, notes);
        order(notes);
        return std::move(tree_);
    }

private:
    Options opts_;
    Tree    tree_;
    Node*   tip_ = nullptr;     // the innermost block still open
    int     number_ = 0;

    [[nodiscard]] std::string_view front_matter(std::string_view text) {
        const auto first = std::min(text.find('\n'), text.size());
        const auto bar = [](std::string_view l) { while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.remove_suffix(1); return l; };
        if (bar(text.substr(0, first)) != "---") return text;
        int n = 1;
        for (std::size_t at = first + 1; at < text.size() && n < 400; ++n) {
            const auto nl = std::min(text.find('\n', at), text.size());
            const auto l = bar(text.substr(at, nl - at));
            if (l == "---" || l == "...") {
                if (n == 1) return text;   // (two rules, one under the other)
                tree_.front = std::string(text.substr(first + 1, at - first - 1));
                number_ = n + 1;
                return text.substr(std::min(nl + 1, text.size()));
            }
            if (n == 1 && blank(l)) return text;   // a rule, then a paragraph
            at = nl + 1;
        }
        return text;
    }

    [[nodiscard]] Node* add(Node* parent, K kind) {
        while (leaf(parent->kind) || (parent->kind == K::list && kind != K::item) || (parent->kind != K::list && kind == K::item)) {
            Node* up = parent->parent;
            close(parent);
            parent = up;
        }
        auto n = std::make_unique<Node>();
        n->kind = kind;
        n->line = number_;
        n->parent = parent;
        parent->kids.push_back(std::move(n));
        return tip_ = parent->kids.back().get();
    }

    /// `n` is complete.
    void close(Node* n) {
        n->open = false;
        tip_ = n->parent ? n->parent : n;
        if (n->kind == K::paragraph) {
            take_definitions(*n);
            if (blank_text(n->text)) drop(n);
        } else if (n->kind == K::code && !n->fenced) {   // blank lines at its end are not its
            const auto last = n->text.find_last_not_of(" \t\n");
            n->text.resize(last == std::string::npos ? 0 : std::min(n->text.find('\n', last) + 1, n->text.size()));
        }
    }
    [[nodiscard]] static bool blank_text(std::string_view s) { return s.find_first_not_of(" \t\n") == std::string_view::npos; }
    void drop(Node* n) {
        auto& kids = n->parent->kids;
        std::erase_if(kids, [&](const auto& k) { return k.get() == n; });
    }
    /// [name]: where "title", at a paragraph's start: names for links, not text.
    void take_definitions(Node& n) {
        std::string_view s = n.text;
        int line = n.line;
        while (!s.empty() && s.front() == '[') {
            std::string name;
            Ref ref;
            const auto used = definition(s, name, ref);
            if (used == 0) break;
            ref.line = line;
            tree_.refs.try_emplace(std::move(name), std::move(ref));   // the first of a name counts
            line += static_cast<int>(std::ranges::count(s.substr(0, used), '\n'));
            s.remove_prefix(used);
        }
        if (s.size() != n.text.size()) {
            n.text = std::string(s);
            n.line = line;
        }
    }

    void line(std::string_view text) {
        Line l{text};
        // go on with what is open
        Node* at = tree_.root.get();
        bool all = true;
        while (!at->kids.empty() && at->kids.back()->open) {
            Node* n = at->kids.back().get();
            const auto [in, from] = l.space();
            const bool empty = from >= text.size();
            const char c = empty ? '\0' : text[from];
            bool on = true;
            switch (n->kind) {
                case K::quote:
                    on = in <= 3 && c == '>';
                    if (on) {
                        l.columns(in);
                        l.bytes(1);
                        if (l.peek() == ' ' || l.peek() == '\t') l.columns(1);
                    }
                    break;
                case K::item:
                    if (in >= n->indent) l.columns(n->indent);
                    else if (empty && !n->kids.empty()) l.columns(in);
                    else on = false;
                    break;
                case K::note:
                    if (in >= 4) l.columns(4);
                    else if (empty) l.columns(in);
                    else on = false;
                    break;
                case K::code:
                    if (n->fenced) {
                        const char mark = n->mark;
                        std::size_t e = from;
                        while (e < text.size() && text[e] == mark) ++e;
                        if (in <= 3 && static_cast<int>(e - from) >= n->fence && blank(text.substr(e))) { close(n); return; }
                        l.columns(std::min(in, n->indent));
                    } else if (in >= 4) l.columns(4);
                    else if (empty) l.columns(in);
                    else on = false;
                    break;
                case K::math: {
                    const auto s = cm::strip(text.substr(from));
                    const std::string_view end = n->mark == '$' ? "$$" : "\\]";
                    if (s.ends_with(end)) {
                        const auto last = cm::strip(s.substr(0, s.size() - 2));
                        if (!last.empty()) n->text += std::string(last) + "\n";
                        close(n);
                        return;
                    }
                    break;
                }
                case K::html: on = !(empty && n->html >= 6); break;
                case K::paragraph: case K::table: on = !empty; break;
                case K::heading: case K::rule: on = false; break;
                case K::list: case K::document: break;
            }
            if (!on) { all = false; break; }
            at = n;
        }
        Node* const last = at;
        const bool lazy_tip = tip_->kind == K::paragraph;
        const auto settle = [&] {   // what the line did not go on with is over
            while (tip_ != last && tip_->parent && tip_ != tree_.root.get()) {
                bool inside = false;
                for (const Node* p = last; p; p = p->parent) inside |= p == tip_;
                if (inside) break;
                close(tip_);
            }
        };
        bool settled = false;
        const auto open = [&](K kind, Node* under = nullptr) {
            if (!settled) { settle(); settled = true; }
            if (under) {   // beside `at`, not in it
                while (tip_ != under) close(tip_);
                at = under;
            }
            at = add(at, kind);
            return at;
        };
        bool lazy = lazy_tip;
        int depth = 0;
        for (const Node* n = at; n; n = n->parent) ++depth;
        for (; depth < kDeepest && at->kind != K::code && at->kind != K::html && at->kind != K::math; ++depth) {
            const auto [in, from] = l.space();
            const bool empty = from >= text.size();
            if (empty) break;
            const auto s = text.substr(from);
            const bool deep = in >= 4;
            if (!deep && s[0] == '>') {
                l.columns(in);
                l.bytes(1);
                if (l.peek() == ' ' || l.peek() == '\t') l.columns(1);
                (void)open(K::quote);
            } else if (int level = 0; !deep && s[0] == '#' && (level = static_cast<int>(std::min(s.find_first_not_of('#'), s.size()))) <= 6 &&
                                      (s.size() == static_cast<std::size_t>(level) || s[static_cast<std::size_t>(level)] == ' ' || s[static_cast<std::size_t>(level)] == '\t')) {
                Node* h = open(K::heading);
                h->level = level;
                auto t = cm::strip(s.substr(static_cast<std::size_t>(level)));
                auto cut = t.find_last_not_of('#');   // ## closed ##
                if (cut == std::string_view::npos) t = {};
                else if (cut + 1 < t.size() && (t[cut] == ' ' || t[cut] == '\t')) t = cm::strip(t.substr(0, cut));
                h->text = std::string(t);
                close(h);
                return;
            } else if (!deep && (s.starts_with("```") || s.starts_with("~~~")) &&
                       (s[0] == '~' || !s.substr(std::min(s.find_first_not_of('`'), s.size())).contains('`'))) {
                Node* c = open(K::code);
                c->fenced = true;
                c->mark = s[0];
                c->fence = static_cast<int>(std::min(s.find_first_not_of(s[0]), s.size()));
                c->indent = in;
                c->info = std::string(cm::strip(s.substr(static_cast<std::size_t>(c->fence))));
                return;
            } else if (opts_.github && !deep && (s.starts_with("$$") || s.starts_with("\\[")) && math(s, open)) {
                return;
            } else if (const int kind = deep ? 0 : html_start(s, at->kind == K::paragraph || (lazy && !settled && at == last)); kind > 0) {
                open(K::html)->html = kind;
                break;
            } else if (std::string_view t = cm::rstrip(s); !deep && at->kind == K::paragraph && (t[0] == '=' || t[0] == '-') && t.find_first_not_of(t[0]) == std::string_view::npos) {
                take_definitions(*at);   // (names alone have no line under them to be a title)
                if (!blank_text(at->text)) {
                    at->kind = K::heading;
                    at->level = t[0] == '=' ? 1 : 2;
                    while (!at->text.empty() && (at->text.back() == '\n' || at->text.back() == ' ')) at->text.pop_back();
                    close(at);
                    return;
                }
                break;
            } else if (!deep && !(at->kind == K::paragraph && !all) && rule(s)) {
                close(open(K::rule));
                return;
            } else if (!deep && item(l, in, from, at, open)) {   // (its mark is taken: what follows may open more)
            } else if (deep && !lazy && at->kind != K::paragraph && at->kind != K::table) {
                l.columns(4);
                (void)open(K::code);
                break;
            } else if (std::size_t e = 0; opts_.github && !deep && s.starts_with("[^") && (e = s.find("]:")) != std::string_view::npos && e > 2 &&
                                          s.substr(2, e - 2).find_first_of(" \t[]") == std::string_view::npos) {
                l.columns(in);
                l.bytes(e + 2);
                l.columns(l.space().first);
                open(K::note)->info = std::string(s.substr(2, e - 2));
            } else break;
            if (leaf(at->kind) || at->kind == K::code) break;
            lazy = false;
        }

        // what is left is text
        const auto [in, from] = l.space();
        const bool empty = from >= text.size();
        if (empty && !at->kids.empty()) at->kids.back()->last_blank = true;
        const bool counts = empty && at->kind != K::quote && at->kind != K::heading && at->kind != K::rule && !(at->kind == K::code && at->fenced) &&
                            !(at->kind == K::item && at->kids.empty() && at->line == number_);
        at->last_blank = counts;
        for (Node* n = at->parent; n; n = n->parent) n->last_blank = false;
        if (!settled && !all && !empty && lazy_tip && tip_->kind == K::paragraph) {   // a paragraph goes on, its marks left out
            tip_->text += std::string(text.substr(from)) + "\n";
            return;
        }
        if (!settled) settle();
        if (takes_lines(at->kind)) {
            if (at->kind == K::table) { row(*at, text.substr(from)); return; }
            if (at->kind == K::paragraph) {
                if (opts_.github && table(at, text.substr(from))) return;
                at->text += std::string(text.substr(from)) + "\n";
                return;
            }
            at->text += l.left() + "\n";
            if (at->kind == K::html && html_ends(at->html, text.substr(std::min(l.at, text.size())))) close(at);
        } else if (!empty) {
            l.columns(in);
            Node* p = add(at, K::paragraph);
            p->text = std::string(text.substr(from)) + "\n";
        }
    }

    /// $$ ... $$ and \[ ... \] on lines of their own.
    bool math(std::string_view s, const auto& open) {
        s = cm::strip(s);
        const bool tex = s[0] == '\\';
        const std::string_view end = tex ? "\\]" : "$$";
        auto in = s.substr(2);
        if (const auto e = in.find(end); e != std::string_view::npos) {   // on one line, and nothing after it
            if (!blank(in.substr(e + 2)) || blank(in.substr(0, e))) return false;
            Node* m = open(K::math);
            m->text = std::string(cm::strip(in.substr(0, e)));
            close(m);
            return true;
        }
        if (tex && !blank(in)) return false;   // "\[not maths" is a bracket
        Node* m = open(K::math);
        m->mark = tex ? '\\' : '$';
        if (!blank(in)) m->text = std::string(cm::strip(in)) + "\n";
        return true;
    }

    /// A list's item starting at `from` of the line: opened, and the line past its mark.
    bool item(Line& l, int in, std::size_t from, Node*& at, const auto& open) {
        const auto s = l.s.substr(from);
        std::size_t n = 0;
        char mark = 0;
        int start = 1;
        if (s[0] == '-' || s[0] == '+' || s[0] == '*') mark = s[0], n = 1;
        else {
            while (n < s.size() && n < 10 && digit(s[n])) ++n;
            if (n == 0 || n > 9 || n >= s.size() || (s[n] != '.' && s[n] != ')')) return false;
            start = std::stoi(std::string(s.substr(0, n)));
            mark = s[n++];
        }
        if (n < s.size() && s[n] != ' ' && s[n] != '\t') return false;
        const bool nothing = blank(s.substr(n));
        const bool ordered = mark == '.' || mark == ')';
        if (at->kind == K::paragraph && (nothing || (ordered && start != 1))) return false;   // (a wrapped line that begins with a number)
        l.columns(in);
        l.bytes(n);
        const int gap = l.space().first;
        int past = gap;
        if (nothing || gap >= 5) past = 1;
        l.columns(nothing ? gap : past);
        if (nothing) past = 1;
        Node* list = at->kind == K::list ? at : nullptr;
        if (!list || list->ordered != ordered || list->mark != mark) {
            list = open(K::list, list ? list->parent : nullptr);   // (another mark: another list)
            list->ordered = ordered;
            list->mark = mark;
            list->start = start;
        }
        Node* it = open(K::item);
        it->indent = in + static_cast<int>(n) + past;
        return true;
    }
    /// The line under a paragraph's last one makes it a table's heading.
    bool table(Node*& at, std::string_view s) {
        const std::string sides = columns(s);
        if (sides.empty()) return false;
        auto& t = at->text;
        const auto cut = t.size() < 2 ? std::string::npos : t.rfind('\n', t.size() - 2);
        const std::string head = t.substr(cut == std::string::npos ? 0 : cut + 1);
        const auto names = cells(cm::strip(std::string_view(head).substr(0, head.find('\n'))));
        if (names.size() != sides.size()) return false;
        Node* const p = at;
        Node* const parent = p->parent;
        t.resize(cut == std::string::npos ? 0 : cut + 1);
        close(p);
        Node* n = add(parent, K::table);
        n->line = number_ - 1;
        n->align = sides;
        at = n;
        row(*n, head.substr(0, head.find('\n')));
        return true;
    }
    static void row(Node& n, std::string_view s) { n.text += std::string(s) + "\n"; }

    static bool ends_blank(const Node& n) {
        for (const Node* p = &n; p;) {
            if (p->last_blank) return true;
            p = (p->kind == K::list || p->kind == K::item) && !p->kids.empty() ? p->kids.back().get() : nullptr;
        }
        return false;
    }
    /// Lists with a blank line between their items, or between an item's blocks, are loose.
    static void tighten(Node& n) {
        if (n.kind == K::list)
            for (std::size_t i = 0; i < n.kids.size() && n.tight; ++i) {
                const Node& it = *n.kids[i];
                if (i + 1 < n.kids.size() && ends_blank(it)) n.tight = false;
                for (std::size_t k = 0; k < it.kids.size() && n.tight; ++k)
                    if ((i + 1 < n.kids.size() || k + 1 < it.kids.size()) && ends_blank(*it.kids[k])) n.tight = false;
            }
        for (auto& k : n.kids) tighten(*k);
    }

    static void gather(Node& n, std::map<std::string, Node*>& notes) {
        if (n.kind == K::note) notes.try_emplace(cm::normalize_label(n.info), &n);
        for (auto& k : n.kids) gather(*k, notes);
    }
    void spans(Node& n, const std::map<std::string, Node*>& notes) {
        if (n.kind == K::item && opts_.github && !n.kids.empty() && n.kids[0]->kind == K::paragraph) {
            auto& t = n.kids[0]->text;
            if (t.size() > 3 && t[0] == '[' && (t[1] == ' ' || t[1] == 'x' || t[1] == 'X') && t[2] == ']' && (t[3] == ' ' || t[3] == '\t' || t[3] == '\n')) {
                n.task = t[1] == ' ' ? ' ' : 'x';
                t.erase(0, 4);
            }
        }
        if (n.kind == K::quote && opts_.github && !n.kids.empty() && n.kids[0]->kind == K::paragraph) {
            Node& p = *n.kids[0];
            const auto nl = std::min(p.text.find('\n'), p.text.size());
            const auto first = cm::ascii_lower(cm::strip(std::string_view(p.text).substr(0, nl)));
            for (const char* a : {"note", "tip", "important", "warning", "caution"})
                if (first == std::string("[!") + a + "]") {
                    n.info = a;
                    p.text.erase(0, nl + 1);
                    ++p.line;
                }
            if (!n.info.empty() && blank_text(p.text)) n.kids.erase(n.kids.begin());
        }
        if (n.kind == K::paragraph || n.kind == K::heading) n.spans = inlines(cm::strip(trimmed(n.text)), tree_, notes, opts_);
        if (n.kind == K::table) {
            std::string_view t = n.text;
            while (!t.empty()) {
                const auto nl = std::min(t.find('\n'), t.size());
                n.rows.emplace_back();
                auto c = cells(t.substr(0, nl));
                c.resize(n.align.size());
                for (const auto& cell : c) n.rows.back().push_back(inlines(cell, tree_, notes, opts_));
                t.remove_prefix(std::min(nl + 1, t.size()));
            }
        }
        for (auto& k : n.kids) spans(*k, notes);
    }
    [[nodiscard]] static std::string_view trimmed(std::string_view s) {
        while (!s.empty() && (s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
        return s;
    }
    /// Footnotes are numbered as they are first meant; one nobody means is not shown.
    void order(const std::map<std::string, Node*>& notes) {
        if (notes.empty()) return;
        const std::function<void(const std::list<Inline>&)> meant = [&](const std::list<Inline>& in) {
            for (const auto& s : in) {
                if (s.kind == Inline::Kind::note)
                    if (const auto it = notes.find(cm::normalize_label(s.text)); it != notes.end() && std::ranges::find(tree_.notes, it->second) == tree_.notes.end())
                        tree_.notes.push_back(it->second);
                meant(s.kids);
            }
        };
        const std::function<void(const Node&, bool)> walk = [&](const Node& n, bool inside) {
            if (n.kind == K::note && !inside) return;
            meant(n.spans);
            for (const auto& r : n.rows) for (const auto& c : r) meant(c);
            for (const auto& k : n.kids) walk(*k, false);
        };
        walk(*tree_.root, false);
        for (std::size_t i = 0; i < tree_.notes.size(); ++i) walk(*tree_.notes[i], true);   // (one note may mean another)
    }
};

} // namespace

Tree read(std::string_view text, Options opts) { return Reader(opts).read(text); }

} // namespace eemacs::core::markdown::tree
