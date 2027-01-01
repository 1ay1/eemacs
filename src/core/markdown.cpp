// eemacs::core — markdown.hpp: the syntax tree as a flat run of blocks, with
// the HTML among it understood. A tag holds whatever is between it and its
// closing one, Markdown too (<div align="center">, a blank line, a heading),
// so what is open is kept from block to block.

#include <eemacs/core/markdown.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <optional>
#include <utility>

#include "markdown_tree.hpp"

#include <maya/widget/xibe/markdown/engine/cm_util.hpp>

namespace eemacs::core::markdown {

namespace {

namespace cm = maya::md_detail::engine;
using tree::Inline;
using tree::Node;

/// <name attr="value" ...> or </name>, from the text of one.
struct Tag {
    std::string name;
    bool        close = false, alone = false;
    std::string_view text;
    explicit Tag(std::string_view s) : text(s) {
        std::size_t i = 1;
        if (i < s.size() && s[i] == '/') close = true, ++i;
        while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '-')) name += static_cast<char>(std::tolower(static_cast<unsigned char>(s[i++])));
        alone = s.size() > 2 && s[s.size() - 2] == '/';
    }
    [[nodiscard]] std::optional<std::string> get(std::string_view attr) const {
        std::size_t i = 1 + name.size();
        const auto spaces = [&] { while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i; };
        while (i < text.size()) {
            spaces();
            const auto from = i;
            while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])) && !std::string_view("=/>").contains(text[i])) ++i;
            if (i == from) { ++i; continue; }
            const std::string is = cm::ascii_lower(text.substr(from, i - from));
            spaces();
            std::string value;
            if (i < text.size() && text[i] == '=') {
                ++i;
                spaces();
                if (i < text.size() && (text[i] == '"' || text[i] == '\'')) {
                    const auto e = std::min(text.find(text[i], i + 1), text.size());
                    value = std::string(text.substr(i + 1, e - i - 1));
                    i = e + 1;
                } else {
                    const auto was = i;
                    while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])) && text[i] != '>') ++i;
                    value = std::string(text.substr(was, i - was));
                }
            }
            if (is == attr) return cm::decode_entities(value);
        }
        return std::nullopt;
    }
    [[nodiscard]] std::string at(std::string_view attr) const { return get(attr).value_or(""); }
    /// The side it puts what it holds on, or `was`.
    [[nodiscard]] char side(char was) const {
        std::string a = cm::ascii_lower(at("align"));
        if (const std::string st = cm::ascii_lower(at("style")); a.empty() && st.contains("text-align"))
            a = std::string(cm::strip(std::string_view(st).substr(std::min(st.find(':', st.find("text-align")) + 1, st.size()))));
        if (name == "center" || a.starts_with("center") || a.starts_with("middle")) return 'c';
        return a.starts_with("right") ? 'r' : a.starts_with("left") ? 'l' : was;
    }
};
/// How long the tag (or comment) at the start of `s` is, its quoted values passed over; 0: none.
[[nodiscard]] std::size_t tag_end(std::string_view s) {
    if (s.starts_with("<!--")) { const auto e = s.find("-->"); return e == std::string_view::npos ? s.size() : e + 3; }
    if (s.size() < 3 || (!std::isalpha(static_cast<unsigned char>(s[1])) && s[1] != '/' && s[1] != '!' && s[1] != '?')) return 0;
    char quote = 0;
    for (std::size_t i = 1; i < s.size(); ++i) {
        if (quote) { if (s[i] == quote) quote = 0; }
        else if (s[i] == '"' || s[i] == '\'') quote = s[i];
        else if (s[i] == '>') return i + 1;
    }
    return 0;
}

struct Style {
    int  bold = 0, italic = 0, strike = 0, mark = 0, under = 0, small = 0, code = 0, lift = 0;
    std::string link;
};

/// A line of text being made: spans in the style of what is open around them.
class Flow {
public:
    std::vector<Span>        out;
    std::vector<std::string> names;     // what is in it can be linked to by
    const std::vector<Node*>* notes = nullptr;

    void words(std::string_view s, bool own = false) {   // own: a span by itself, not more of the last
        if (s.empty()) return;
        Span n = span(std::string(s));
        if (!own && !out.empty() && !out.back().image && !out.back().math && !n.code && same(out.back(), n)) out.back().text += n.text;
        else out.push_back(std::move(n));
    }
    /// HTML's: any run of space is one, and one at the start is none.
    void loose(std::string_view s) {
        std::string t;
        const std::string is = cm::decode_entities(s);
        bool gap = out.empty() || (!out.back().image && !out.back().math && !out.back().text.empty() && (out.back().text.back() == ' ' || out.back().text.back() == '\n'));
        for (const char c : is) {
            if (c == ' ' || c == '\n' || c == '\t' || c == '\r') { if (!gap) t += ' '; gap = true; }
            else t += c, gap = false;
        }
        words(t);
    }
    void add(const std::list<Inline>& l) {
        using K = Inline::Kind;
        for (const auto& s : l) switch (s.kind) {
            case K::text: words(s.text); break;
            case K::soft: words(" "); break;
            case K::hard: words("\n"); break;
            case K::code: ++st_.code; words(s.text, true); --st_.code; break;
            case K::math: { Span m = span(s.text); m.math = true; m.code = s.display; out.push_back(std::move(m)); break; }
            case K::emph: ++st_.italic; add(s.kids); --st_.italic; break;
            case K::strong: ++st_.bold; add(s.kids); --st_.bold; break;
            case K::strike: ++st_.strike; add(s.kids); --st_.strike; break;
            case K::mark: ++st_.mark; add(s.kids); --st_.mark; break;
            case K::link: { const auto was = std::exchange(st_.link, s.dest); add(s.kids); st_.link = was; break; }
            case K::image: {
                Span p = span(tree::plain(s.kids));
                if (p.text.empty()) p.text = s.dest;
                picture(std::move(p), s.dest);
                break;
            }
            case K::note: {
                const auto id = cm::normalize_label(s.text);
                std::size_t n = 0;
                while (notes && n < notes->size() && cm::normalize_label((*notes)[n]->info) != id) ++n;
                Span m = span(std::to_string(n + 1));
                m.link = "#fn-" + id;
                m.lift = 1;
                out.push_back(std::move(m));
                names.push_back("fnref-" + id);
                break;
            }
            case K::html: tag(Tag(s.text)); break;
        }
    }
    void picture(Span p, std::string file) {
        p.image = true;
        p.code = false;
        p.to = std::move(p.link);
        p.link = std::move(file);
        p.dark = dark_;
        out.push_back(std::move(p));
    }
    /// A tag among words; one that is not known is not shown (what it holds is).
    void tag(const Tag& t) {
        const std::string& n = t.name;
        if (n.empty()) return;
        if (!t.close)
            for (const char* a : {"id", "name"})
                if (auto is = t.at(a); !is.empty() && (n == "a" || a[0] == 'i')) names.push_back(std::move(is));
        if (n == "br") { if (!out.empty()) words("\n"); return; }
        if (n == "img") {
            const std::string src = t.at("src"), alt = t.at("alt");
            if (src.empty()) return;
            Span p = span(alt.empty() ? src : alt);
            const std::string w = t.at("width"), h = t.at("height"), css = t.at("style");
            p.w = std::strtof(w.c_str(), nullptr);
            p.percent = w.ends_with('%');
            if (!h.ends_with('%')) p.h = std::strtof(h.c_str(), nullptr);
            if (const auto at = css.find("width:"); p.w <= 0 && at != std::string::npos && (at == 0 || css[at - 1] != '-')) {
                p.w = std::strtof(css.c_str() + at + 6, nullptr);
                p.percent = css.substr(at, css.find(';', at) - at).ends_with('%');
            }
            picture(std::move(p), src);
            return;
        }
        if (n == "source") {   // <picture>: the one for a dark page
            if (cm::ascii_lower(t.at("media")).contains("dark")) {
                const std::string set = t.at("srcset");
                dark_ = set.substr(0, set.find_first_of(" ,"));
            }
            return;
        }
        if (n == "picture") { dark_.clear(); return; }
        if (t.close) {
            for (std::size_t i = open_.size(); i-- > 0;)
                if (open_[i].first == n) { st_ = std::move(open_[i].second); open_.resize(i); return; }
            return;
        }
        if (t.alone || open_.size() > 60) return;
        const Style was = st_;
        if (n == "b" || n == "strong") ++st_.bold;
        else if (n == "i" || n == "em" || n == "cite" || n == "var" || n == "dfn") ++st_.italic;
        else if (n == "s" || n == "del" || n == "strike") ++st_.strike;
        else if (n == "u" || n == "ins") ++st_.under;
        else if (n == "mark") ++st_.mark;
        else if (n == "small") ++st_.small;
        else if (n == "kbd" || n == "code" || n == "samp" || n == "tt") ++st_.code;
        else if (n == "sup") st_.lift = 1;
        else if (n == "sub") st_.lift = -1;
        else if (n == "a") { if (auto to = t.at("href"); !to.empty()) st_.link = std::move(to); }
        else return;
        open_.emplace_back(n, was);
    }
    [[nodiscard]] bool empty() const {
        return std::ranges::all_of(out, [](const Span& s) { return !s.image && !s.math && s.text.find_first_not_of(" \n") == std::string::npos; });
    }
    [[nodiscard]] std::vector<Span> take() {
        while (!out.empty() && !out.back().image && !out.back().math && !out.back().code) {
            auto& t = out.back().text;
            while (!t.empty() && (t.back() == ' ' || t.back() == '\n')) t.pop_back();
            if (!t.empty()) break;
            out.pop_back();
        }
        return std::exchange(out, {});
    }
    void weigh(int by) { st_.bold += by; }

private:
    Style st_;
    std::vector<std::pair<std::string, Style>> open_;
    std::string dark_;

    [[nodiscard]] Span span(std::string t) const {
        Span s;
        s.text = std::move(t);
        s.bold = st_.bold > 0;
        s.italic = st_.italic > 0;
        s.code = st_.code > 0;
        s.strike = st_.strike > 0;
        s.mark = st_.mark > 0;
        s.under = st_.under > 0;
        s.small = st_.small > 0;
        s.lift = st_.lift;
        s.link = st_.link;
        return s;
    }
    [[nodiscard]] static bool same(const Span& a, const Span& b) {
        return a.bold == b.bold && a.italic == b.italic && a.code == b.code && a.strike == b.strike && a.link == b.link && a.mark == b.mark &&
               a.under == b.under && a.small == b.small && a.lift == b.lift;
    }
};

class Maker {
public:
    explicit Maker(const tree::Tree& t) : t_(t) { text_.notes = &t.notes; }

    [[nodiscard]] std::vector<Block> all() {
        kids(*t_.root);
        settle();
        open_.clear();
        side_ = 'l';
        fold_ = -1;
        at_ = {};
        cell_ = false;
        if (!t_.notes.empty()) {
            emit(Block::Kind::rule, t_.notes.front()->line);
            int n = 0;
            for (const Node* note : t_.notes) {
                const std::string id = cm::normalize_label(note->info);
                Block b;
                b.kind = Block::Kind::item;
                b.marker = std::to_string(++n) + ".";
                b.line = note->line;
                b.anchor = "fn-" + id;
                std::size_t from = 0;
                if (!note->kids.empty() && note->kids[0]->kind == Node::Kind::paragraph) text_.add(note->kids[0]->spans), from = 1;
                b.spans = text_.take();
                Span back;
                back.text = " \u21a9";
                back.link = "#fnref-" + id;
                b.spans.push_back(std::move(back));
                out_.push_back(std::move(b));
                at_.indent = 1;
                for (std::size_t i = from; i < note->kids.size(); ++i) block(*note->kids[i]);
                at_.indent = 0;
            }
        }
        return std::move(out_);
    }

private:
    struct Place { int quote = 0, outer = 0, indent = 0; std::string alert; };
    struct Open {
        std::string name;
        char  side;        // as it was before it
        int   fold;
        Place at;
        bool  ordered = false;
        int   n = 0;       // a list's items so far; a heading's level
    };

    const tree::Tree&  t_;
    std::vector<Block> out_;
    Slugs              slugs_;
    Flow               text_;
    Place              at_;
    char               side_ = 'l';
    int                fold_ = -1;
    std::vector<Open>  open_;          // the tags around this place
    std::string        marker_;        // of the <li> whose first line is still to come
    int                line_ = 0;
    std::optional<Block> table_;       // a <table> being read
    bool               cell_ = false;  // in one of its cells

    Block& emit(Block::Kind k, int line) {
        Block b;
        b.kind = k == Block::Kind::paragraph && at_.quote > 0 && at_.indent == 0 ? Block::Kind::quote : k;
        b.line = line;
        b.quote = at_.quote;
        b.outer = at_.outer;
        b.indent = at_.indent;
        b.alert = at_.alert;
        b.side = side_;
        b.fold = fold_;
        b.names = std::exchange(text_.names, {});
        out_.push_back(std::move(b));
        return out_.back();
    }
    [[nodiscard]] Open* find(std::string_view name) {
        for (auto i = open_.size(); i-- > 0;) if (open_[i].name == name) return &open_[i];
        return nullptr;
    }

    void kids(const Node& n) { for (const auto& k : n.kids) block(*k); }

    void block(const Node& n) {
        using K = Node::Kind;
        using B = Block::Kind;
        line_ = n.line;
        if (n.kind == K::html) { markup(n.text); return; }
        if (cell_) { in_cell(n); return; }
        switch (n.kind) {
            case K::document: case K::item: kids(n); break;
            case K::note: case K::html: break;
            case K::paragraph: {
                text_.add(n.spans);
                if (find("summary")) break;
                paragraph(n.line);
                break;
            }
            case K::heading: {
                text_.add(n.spans);
                auto spans = text_.take();
                Block& b = emit(B::heading, n.line);
                b.level = n.level;
                b.spans = std::move(spans);
                b.anchor = slugs_.next(tree::plain(n.spans));
                break;
            }
            case K::quote: {
                const Place was = at_;
                at_.outer += at_.indent;
                at_.indent = 0;
                ++at_.quote;
                at_.alert = n.info;
                const auto from = out_.size();
                kids(n);
                if (!n.info.empty() && out_.size() == from) emit(B::paragraph, n.line);   // (an alert that says nothing more)
                at_ = was;
                break;
            }
            case K::list: {
                int k = n.start;
                for (const auto& it : n.kids) {
                    const bool first = !it->kids.empty() && it->kids[0]->kind == K::paragraph;
                    if (first) text_.add(it->kids[0]->spans);
                    auto spans = text_.take();
                    Block& b = emit(B::item, it->line);
                    b.level = std::exchange(b.indent, 0);
                    b.marker = it->task ? (it->task == 'x' ? "\u2611" : "\u2610") : n.ordered ? std::to_string(k) + "." : "\u2022";
                    ++k;
                    b.spans = std::move(spans);
                    b.loose = !n.tight;
                    ++at_.indent;
                    for (std::size_t i = first ? 1 : 0; i < it->kids.size(); ++i) block(*it->kids[i]);
                    --at_.indent;
                }
                break;
            }
            case K::code: case K::math: {
                std::string lang = cm::decode_entities(n.info);
                const bool maths = n.kind == K::math || lang == "math";
                Block& b = emit(maths ? B::math : B::code, n.line);
                b.text = n.text;
                while (!b.text.empty() && b.text.back() == '\n' && (maths || b.text.size() == n.text.size())) b.text.pop_back();
                b.lang = maths ? "" : std::move(lang);
                break;
            }
            case K::rule: emit(B::rule, n.line); break;
            case K::table: {
                std::vector<std::vector<std::vector<Span>>> rows;
                for (const auto& r : n.rows) {
                    rows.emplace_back();
                    for (const auto& c : r) { text_.add(c); rows.back().push_back(text_.take()); }
                }
                // Markdown can't write a table without a heading: an empty one is meant as none
                const bool none = rows.size() > 1 && std::ranges::all_of(rows[0], [](const auto& c) { return c.empty(); });
                if (none) rows.erase(rows.begin());
                Block& b = emit(B::table, n.line + (none ? 2 : 0));
                b.rows = std::move(rows);
                b.plain_head = none;
                for (const char c : n.align) b.align += c == '-' ? 'l' : c;
                break;
            }
        }
    }
    /// Markdown between <td> and </td>: a cell holds lines, not blocks.
    void in_cell(const Node& n) {
        using K = Node::Kind;
        if (!text_.empty() && n.kind != K::list && n.kind != K::item) text_.words("\n");
        if (n.kind == K::item) { if (!text_.empty()) text_.words("\n"); text_.words("\u2022 "); }
        if (n.kind == K::heading) text_.weigh(1);
        if (n.kind == K::code) { Span s; s.text = n.text; while (s.text.ends_with('\n')) s.text.pop_back(); s.code = true; text_.out.push_back(std::move(s)); }
        text_.add(n.spans);
        if (n.kind == K::heading) text_.weigh(-1);
        for (const auto& k : n.kids) block(*k);
    }

    /// The words so far as a paragraph, or whatever the tags around them make them.
    void paragraph(int line) {
        if (cell_ || find("summary")) return;
        if (text_.empty() && marker_.empty()) {
            if (text_.names.empty() || text_.out.empty()) { text_.out.clear(); return; }   // (names wait for the next block)
        }
        auto spans = text_.take();
        if (!marker_.empty()) {
            Block& b = emit(Block::Kind::item, line);
            b.level = std::max(0, b.indent - 1);
            b.indent = 0;
            b.marker = std::exchange(marker_, {});
            b.spans = std::move(spans);
            return;
        }
        for (const char* h : {"h1", "h2", "h3", "h4", "h5", "h6"})
            if (find(h)) {
                std::string words;
                for (const auto& s : spans) if (!s.image) words += s.text;
                Block& b = emit(Block::Kind::heading, line);
                b.level = h[1] - '0';
                b.anchor = slugs_.next(words);
                b.spans = std::move(spans);
                return;
            }
        emit(Block::Kind::paragraph, line).spans = std::move(spans);
    }
    void settle() { paragraph(line_); }

    void markup(std::string_view s) {
        std::size_t counted = 0;
        for (std::size_t i = 0; i < s.size();) {
            if (s[i] != '<') {
                const auto e = std::min(s.find('<', i), s.size());
                text_.loose(s.substr(i, e - i));
                i = e;
                continue;
            }
            const auto n = tag_end(s.substr(i));
            if (n == 0) { text_.loose(s.substr(i, 1)); ++i; continue; }
            const Tag t(s.substr(i, n));
            i += n;
            if (!t.close && (t.name == "script" || t.name == "style" || t.name == "svg" || t.name == "head" || t.name == "template")) {
                const auto e = cm::ascii_lower(s.substr(i)).find("</" + t.name);
                i = e == std::string::npos ? s.size() : std::min(s.find('>', i + e), s.size() - 1) + 1;
                continue;
            }
            line_ += static_cast<int>(std::ranges::count(s.substr(counted, i - n - counted), '\n'));
            counted = i - n;
            if (!t.close && t.name == "pre") {
                const auto e = std::min(cm::ascii_lower(s.substr(i)).find("</pre"), s.size() - i);
                pre(t, s.substr(i, e));
                i = std::min(s.find('>', i + e), s.size() - 1) + 1;
                continue;
            }
            if (!block_tag(t)) text_.tag(t);
        }
        if (!cell_) settle();
    }
    void pre(const Tag& t, std::string_view in) {
        if (!cell_) settle();
        std::string lang = t.at("lang"), text;
        for (std::size_t i = 0; i < in.size();) {
            if (in[i] == '<')
                if (const auto n = tag_end(in.substr(i))) {
                    const Tag inner(in.substr(i, n));
                    for (const std::string& c = inner.at("class"); lang.empty() && c.starts_with("language-");) lang = c.substr(9, c.find(' ') == std::string::npos ? c.npos : c.find(' ') - 9);
                    i += n;
                    continue;
                }
            if (const auto n = cm::decode_entity(in, i, text)) { i += n; continue; }
            text += in[i++];
        }
        if (text.starts_with('\n')) text.erase(0, 1);
        while (text.ends_with('\n') || text.ends_with(' ')) text.pop_back();
        if (cell_) { Span s; s.text = std::move(text); s.code = true; text_.out.push_back(std::move(s)); return; }
        Block& b = emit(Block::Kind::code, line_);
        b.lang = std::move(lang);
        b.text = std::move(text);
    }

    /// A tag that makes or ends a block; false: it is one among words.
    bool block_tag(const Tag& t) {
        static constexpr std::string_view kPlain[] = {"address", "article", "aside", "body", "caption", "center", "dd", "div", "dl", "dt", "figcaption", "figure",
                                                      "footer", "header", "html", "main", "nav", "p", "section"};
        const std::string& n = t.name;
        const bool heading = n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6';
        const bool plain = std::ranges::binary_search(kPlain, std::string_view(n));
        const bool table = n == "table" || n == "thead" || n == "tbody" || n == "tfoot" || n == "tr" || n == "td" || n == "th" || n == "colgroup" || n == "col";
        if (!heading && !plain && !table && n != "details" && n != "summary" && n != "ul" && n != "ol" && n != "li" && n != "hr" && n != "blockquote") return false;
        if (table) { in_table(t); return true; }
        if (cell_) {   // its lines, one under the other
            if (!text_.empty() && !text_.out.back().text.ends_with('\n')) text_.words("\n");
            if (n == "li" && !t.close) text_.words("\u2022 ");
            if (heading || n == "summary") text_.weigh(t.close ? -1 : 1);
            return true;
        }
        if (find("summary") && n != "summary" && n != "details") { return true; }   // (<summary><h2>: still one line)
        if (n == "hr") { settle(); emit(Block::Kind::rule, line_); return true; }
        if (t.close) { end(n); return true; }
        settle();
        if (n == "p" || heading) end("p");
        if (n == "li" && open_.size() && open_.back().name == "li") end("li");
        if (n == "dd" || n == "dt") { end("dd"); end("dt"); }
        if (open_.size() > 200) return true;
        for (const char* a : {"id", "name"}) if (auto is = t.at(a); !is.empty()) text_.names.push_back(std::move(is));
        Open o{n, side_, fold_, at_};
        side_ = t.side(side_);
        if (n == "details") {
            Block& b = emit(Block::Kind::fold, line_);
            b.open = t.get("open").has_value();
            fold_ = static_cast<int>(out_.size()) - 1;
        } else if (n == "ul" || n == "ol") {
            o.ordered = n == "ol";
            o.n = std::max(1, std::atoi(t.at("start").c_str())) - 1;
        } else if (n == "li") {
            Open* list = nullptr;
            for (auto i = open_.size(); i-- > 0 && !list;) if (open_[i].name == "ul" || open_[i].name == "ol") list = &open_[i];
            marker_ = list && list->ordered ? std::to_string(++list->n) + "." : "\u2022";
            ++at_.indent;
        } else if (n == "blockquote") {
            at_.outer += at_.indent;
            at_.indent = 0;
            ++at_.quote;
            at_.alert.clear();
        } else if (n == "dd") ++at_.indent;
        else if (n == "dt") text_.weigh(1);
        open_.push_back(std::move(o));
        return true;
    }
    void end(std::string_view name) {
        std::size_t i = open_.size();
        while (i-- > 0) {
            if (open_[i].name == name) break;
            if (name == "li" && (open_[i].name == "ul" || open_[i].name == "ol")) return;
            if ((name == "p" || name == "dd" || name == "dt") && open_[i].name != name) return;
        }
        if (i >= open_.size()) return;
        if (name == "summary") {
            auto spans = text_.take();
            if (fold_ >= 0) out_[static_cast<std::size_t>(fold_)].spans = std::move(spans);
        } else settle();
        if (name == "dt") text_.weigh(-1);
        if (name == "li") marker_.clear();
        side_ = open_[i].side;
        fold_ = open_[i].fold;
        at_ = open_[i].at;
        open_.resize(i);
    }

    void in_table(const Tag& t) {
        const std::string& n = t.name;
        const auto cell_ends = [&] {
            if (!cell_) return;
            cell_ = false;
            if (table_ && !table_->rows.empty()) table_->rows.back().push_back(text_.take()); else text_.out.clear();
        };
        if (n == "table") {
            if (!t.close) {
                if (table_) return;   // (a table in a table: its cells are more of this one's)
                settle();
                table_.emplace();
                table_->line = line_;
                table_->plain_head = true;
                return;
            }
            cell_ends();
            if (!table_) return;
            Block made = std::move(*table_);
            table_.reset();
            text_.out.clear();
            std::erase_if(made.rows, [](const auto& r) { return r.empty(); });
            if (made.rows.empty()) return;
            Block& b = emit(Block::Kind::table, made.line);
            b.rows = std::move(made.rows);
            b.align = std::move(made.align);
            b.plain_head = made.plain_head;
            return;
        }
        if (!table_) return;
        if (n == "tr") { cell_ends(); if (!t.close) table_->rows.emplace_back(); }
        else if (n == "td" || n == "th") {
            cell_ends();
            if (t.close) return;
            if (table_->rows.empty()) table_->rows.emplace_back();
            text_.out.clear();
            cell_ = true;
            const auto k = table_->rows.back().size();
            if (n == "th" && table_->rows.size() == 1) table_->plain_head = false;
            if (table_->align.size() <= k) table_->align += t.side(n == "th" ? 'c' : 'l');
            else if (n == "td" && table_->rows.size() == 2) table_->align[k] = t.side('l');
        } else cell_ends();
    }
};

} // namespace

std::string Slugs::next(std::string_view heading) {
    std::string out;
    for (std::size_t i = 0, n = 0; i < heading.size(); i += n) {
        const char32_t c = cm::decode_cp_at(heading, i, n);
        if (n == 0) break;
        if (c == ' ') out += '-';
        else if (c < 0x80) { if (std::isalnum(static_cast<int>(c)) || c == '-' || c == '_') out += static_cast<char>(std::tolower(static_cast<int>(c))); }
        else if (!cm::is_unicode_punct_cp(c) && !cm::is_unicode_whitespace_cp(c) && c != 0xFE0F && c != 0x200D) { const auto low = cm::lookup_case_fold(c); out += low.empty() || low.size() > n + 1 || c == U'\u00df' ? heading.substr(i, n) : low; }
    }
    const int again = seen_[out]++;
    return again == 0 ? out : out + "-" + std::to_string(again);
}

std::vector<Span> inline_spans(std::string_view s) {
    const tree::Tree none;
    Flow f;
    f.add(tree::inlines(s, none, {}, {}));
    return f.take();
}

std::vector<Block> parse(std::string_view text) {
    const auto t = tree::read(text);
    return Maker(t).all();
}

} // namespace eemacs::core::markdown
