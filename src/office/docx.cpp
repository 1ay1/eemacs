// eemacs::office — Word's documents (.docx, .docm, .dotx).
//
// A paragraph says little about itself: what it is comes from its style, from
// the style that one is based on, and from a list's own description.

#include "formula.hpp"
#include "kinds.hpp"
#include "lists.hpp"
#include "parts.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace eemacs::office {

namespace {

using xml::Node;

[[nodiscard]] int number(const std::string& s, int otherwise = 0) { return s.empty() ? otherwise : std::atoi(s.c_str()); }
/// A switch: there without a value is on.
[[nodiscard]] std::optional<bool> toggle(const Node& props, std::string_view name) {
    const Node* n = props.child(name);
    if (!n) return std::nullopt;
    const std::string v = n->at("val");
    return !(v == "0" || v == "false" || v == "off" || v == "none");
}

struct Runs {   // what a style or a run says of its words
    std::optional<bool> bold, italic, strike, code, under, mark, hidden;
    std::optional<int>  lift;
    void over(const Runs& o) {
        const auto put = [](auto& mine, const auto& theirs) { if (theirs) mine = theirs; };
        put(bold, o.bold), put(italic, o.italic), put(strike, o.strike), put(code, o.code), put(under, o.under), put(mark, o.mark), put(hidden, o.hidden), put(lift, o.lift);
    }
};
[[nodiscard]] Runs runs_of(const Node* p) {
    Runs r;
    if (!p) return r;
    r.bold = toggle(*p, "b");
    r.italic = toggle(*p, "i");
    r.strike = toggle(*p, "strike");
    if (!r.strike) r.strike = toggle(*p, "dstrike");
    r.under = toggle(*p, "u");
    r.hidden = toggle(*p, "vanish");
    if (p->child("highlight")) r.mark = p->value("highlight") != "none";
    if (const Node* f = p->child("rFonts"); f && f->has("ascii")) r.code = typewriter(f->at("ascii"));
    if (const Node* v = p->child("vertAlign")) r.lift = v->at("val") == "superscript" ? 1 : v->at("val") == "subscript" ? -1 : 0;
    return r;
}

struct Style {
    std::string   name, based;
    int           heading = 0;    // 1-6; 0: none
    bool          quote = false, code = false, title = false, contents = false;
    std::string   list;           // numId
    int           level = 0;
    char          side = 0;
    Runs          runs;
};

/// numbering.xml: what the lists of a document look like.
void read_lists(const Node& root, Lists& to) {
    using Level = Lists::Level;
    using Levels = Lists::Levels;
    const Node* n = root.child("numbering");
    if (!n) return;
    std::map<std::string, Levels> shapes;
    std::map<std::string, std::string> links, named;
    const auto level = [](const Node& l, Level& to_) {
        if (l.child("numFmt")) to_.format = l.value("numFmt");
        if (l.child("lvlText")) to_.text = l.value("lvlText");
        if (l.child("start")) to_.start = number(l.value("start"), 1);
    };
    for (const Node& a : *n) {
        if (!a.is("abstractNum")) continue;
        const std::string id = a.at("abstractNumId");
        for (const Node& l : a) if (l.is("lvl")) level(l, shapes[id][static_cast<std::size_t>(std::clamp(number(l.at("ilvl")), 0, 8))]);
        if (a.child("numStyleLink")) links[id] = a.value("numStyleLink");
        if (a.child("styleLink")) named[a.value("styleLink")] = id;
    }
    for (const auto& [id, name] : links) if (named.contains(name)) shapes[id] = shapes[named[name]];
    for (const Node& u : *n) {
        if (!u.is("num")) continue;
        const std::string id = u.at("numId"), a = u.value("abstractNumId");
        Levels ls = shapes[a];
        bool own = false;
        for (const Node& o : u) {
            if (!o.is("lvlOverride")) continue;
            Level& l = ls[static_cast<std::size_t>(std::clamp(number(o.at("ilvl")), 0, 8))];
            if (const Node* k = o.child("lvl")) level(*k, l);
            if (o.child("startOverride")) l.start = number(o.value("startOverride"), 1), own = true;
        }
        to.of[id] = ls;
        to.shape[id] = own ? "own " + id : a;   // (its abstractNumId: those that count on from each other)
    }
}

struct Reader {
    const Zip& z;
    Pictures&  pictures;
    std::map<std::string, Style> styles;
    std::string                  plain;   // the style of a paragraph that names none
    Lists                        lists;
    std::map<std::string, Relation> links;
    std::map<std::string, std::string> kept;    // a picture's part -> its file
    std::vector<std::pair<std::string, const Node*>> notes;   // footnotes in the order they are met
    std::map<std::string, const Node*> foot, end, comment;
    std::map<std::string, std::string> note_links_of;
    std::vector<const Node*> said;        // comments of the paragraph being read
    bool changes = false;                 // some of it is a change nobody accepted yet
    int  depth = 0;

    // ── styles ──────────────────────────────────────────────────────────
    void read_styles(const Node& root) {
        const Node* all = root.child("styles");
        if (!all) return;
        for (const Node& s : *all) {
            if (!s.is("style")) continue;
            Style t;
            const std::string type = s.at("type");
            t.name = lower(s.value("name"));
            t.based = s.value("basedOn");
            t.runs = runs_of(s.child("rPr"));
            if (const Node* p = s.child("pPr")) {
                t.list = p->value("numPr/numId");
                t.level = number(p->value("numPr/ilvl"));
                if (p->child("outlineLvl")) if (const int o = number(p->value("outlineLvl"), 9); o < 9) t.heading = o + 1;
                t.side = side(p->value("jc"));
            }
            if (t.name.starts_with("heading ")) t.heading = number(t.name.substr(8));
            t.title = t.name == "title";
            t.quote = t.name.contains("quote") || t.name == "block text";
            t.code = t.name.contains("source code") || t.name.contains("html preformatted") || t.name == "code" || t.name == "macro text" || t.name.contains("verbatim") || t.name.contains("plain text");
            t.contents = t.name.starts_with("toc ") || t.name == "table of figures";
            if (type == "character" && t.code) t.runs.code = true;
            if (type == "paragraph" && (s.at("default") == "1" || s.at("default") == "true")) plain = s.at("styleId");
            styles.emplace(s.at("styleId"), std::move(t));
        }
        // each with what it is based on
        std::map<std::string, Style> whole;
        for (const auto& [id, s] : styles) {
            std::vector<const Style*> chain{&s};
            while (chain.size() < 12) { const auto up = styles.find(chain.back()->based); if (up == styles.end()) break; chain.push_back(&up->second); }
            Style t = *chain.back();
            for (std::size_t i = chain.size() - 1; i-- > 0;) {
                const Style& o = *chain[i];
                t.runs.over(o.runs);
                if (o.heading) t.heading = o.heading;
                if (!o.list.empty()) t.list = o.list, t.level = o.level;
                if (o.side) t.side = o.side;
                t.quote = t.quote || o.quote, t.code = t.code || o.code, t.title = t.title || o.title, t.contents = t.contents || o.contents;
            }
            t.name = s.name;
            whole.emplace(id, std::move(t));
        }
        styles = std::move(whole);
    }
    [[nodiscard]] static char side(const std::string& jc) { return jc == "center" ? 'c' : jc == "right" || jc == "end" ? 'r' : jc.empty() ? '\0' : 'l'; }
    [[nodiscard]] const Style* style(const std::string& id) const { const auto it = styles.find(id); return it == styles.end() ? nullptr : &it->second; }

    // ── words ───────────────────────────────────────────────────────────
    struct Para {
        Words words;
        Runs  style;       // its style's
        bool  heading = false;
        std::string link;
        bool  gone = false, fresh = false;   // taken out, put in: a change nobody accepted
        struct Field { std::string code; bool result = false; std::string was; };
        std::vector<Field> fields;
        bool  breaks = false;   // a page ends in it
        std::vector<std::string> formulas;   // on lines of their own
        std::vector<std::pair<std::string, char>> boxes;
    };

    [[nodiscard]] Look look(const Node* props, const Para& p) const {
        Runs r = p.style;
        if (props) {
            if (const Style* s = style(props->value("rStyle"))) r.over(s->runs);
            r.over(runs_of(props));
        }
        Look l;
        l.bold = r.bold.value_or(false) && !p.heading;
        l.italic = r.italic.value_or(false);
        l.strike = r.strike.value_or(false) || p.gone;
        l.code = r.code.value_or(false);
        l.mark = r.mark.value_or(false);
        l.lift = r.lift.value_or(0);
        l.link = p.link;
        l.under = (r.under.value_or(false) && p.link.empty()) || p.fresh;
        return l;
    }
    [[nodiscard]] static bool unseen(const Node* props) { const auto h = props ? toggle(*props, "vanish") : std::nullopt; return h.value_or(false); }

    void run(const Node& r, Para& p) {
        const Node* const props = r.child("rPr");
        if (unseen(props)) return;
        const Look l = look(props, p);
        for (const Node& k : r) {
            const auto is = xml::local(k.name);
            const bool code = !p.fields.empty() && !p.fields.back().result;
            if (is == "fldChar") { field(k.at("fldCharType"), p); continue; }
            if (is == "instrText") { if (!p.fields.empty()) p.fields.back().code += k.all_text(); continue; }
            if (code) continue;
            if (is == "t" || is == "delText") {
                std::string t = k.all_text();
                if (const Node* f = props ? props->child("rFonts") : nullptr; f && (f->at("ascii") == "Symbol" || f->at("ascii").starts_with("Wingdings")) && t.size() <= 3 && static_cast<unsigned char>(t[0]) >= 0xEF) {
                    const char32_t c = (static_cast<char32_t>(t[0]) & 15) << 12 | (static_cast<char32_t>(t[1]) & 63) << 6 | (static_cast<char32_t>(t[2]) & 63);
                    t = symbol(c, f->at("ascii"));
                }
                const auto caps = props ? toggle(*props, "caps") : std::nullopt;
                if (caps.value_or(false)) for (char& c : t) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
                p.words.add(t, l);
            } else if (is == "tab") p.words.add("\t", l);
            else if (is == "br") { if (k.at("type") == "page") p.breaks = true; else if (k.at("type") != "column") p.words.add("\n", l); }
            else if (is == "cr") p.words.add("\n", l);
            else if (is == "noBreakHyphen") p.words.add("\u2011", l);
            else if (is == "sym") p.words.add(symbol(static_cast<char32_t>(std::strtoul(k.at("char").c_str(), nullptr, 16)), k.at("font")), l);
            else if (is == "footnoteReference" || is == "endnoteReference") note(k.at("id"), is[0] == 'e', p);
            else if (is == "commentReference") { if (const auto it = comment.find(k.at("id")); it != comment.end()) said.push_back(it->second); }
            else if (is == "drawing" || is == "pict" || is == "object") drawing(k, p);
            else if (is == "AlternateContent") alternate(k, p);
            else if (is == "ruby") { for (const Node& b : k) if (b.is("rubyBase")) inline_(b, p); }
        }
    }
    void field(const std::string& what, Para& p) {
        if (what == "begin") { if (p.fields.size() < 50) p.fields.push_back({{}, false, p.link}); }
        else if (p.fields.empty()) return;
        else if (what == "separate") {
            p.fields.back().result = true;
            const std::string c = trimmed(p.fields.back().code);
            if (!lower(c.substr(0, 9)).starts_with("hyperlink")) return;
            const auto a = c.find('"'), b = a == c.npos ? a : c.find('"', a + 1);
            if (b != c.npos && !c.substr(0, a).contains("\\l")) p.link = c.substr(a + 1, b - a - 1);
            else if (b != c.npos) p.link = to_mark(c.substr(a + 1, b - a - 1));
        } else if (what == "end") { p.link = p.fields.back().was; p.fields.pop_back(); }
    }
    void note(const std::string& id, bool at_end, Para& p) {
        const auto& from = at_end ? end : foot;
        const auto it = from.find(id);
        if (it == from.end()) return;
        const std::string name = (at_end ? "e" : "") + id;
        p.words.raw("[^" + name + "]");
        if (std::ranges::none_of(notes, [&](const auto& n) { return n.first == name; })) notes.emplace_back(name, it->second);
    }
    void alternate(const Node& k, Para& p) {   // the same said twice: the new way, or for old programs
        const Node* c = k.child("Choice");
        if (const Node* f = k.child("Fallback"); f && (!c || (!c->deep("blip") && !c->deep("txbxContent")))) c = f;
        if (c) for (const Node& d : *c) if (d.is("drawing") || d.is("pict") || d.is("object")) drawing(d, p);
    }

    // ── pictures ────────────────────────────────────────────────────────
    [[nodiscard]] std::string picture(const std::string& id) {
        const auto it = links.find(id);
        if (it == links.end() || it->second.outside) return {};
        const auto [at, fresh] = kept.try_emplace(it->second.target);
        if (fresh) at->second = pictures.keep(z.read(it->second.target));
        return at->second;
    }
    void drawing(const Node& d, Para& p) {
        if (const Node* box = d.deep("txbxContent")) {   // words in a frame
            Page in;
            blocks(*box, in);
            if (!in.empty()) p.boxes.emplace_back(in.take(), 'q');
            if (!d.deep("blip")) return;
        }
        std::string alt, file;
        if (const Node* n = d.deep("docPr")) { alt = n->at("descr"); if (alt.empty()) alt = n->at("title"); }
        double w = 0, h = 0;
        if (const Node* e = d.deep("extent")) w = std::atof(e->at("cx").c_str()) / 9525, h = std::atof(e->at("cy").c_str()) / 9525;
        if (const Node* b = d.deep("blip")) {
            if (const Node* svg = b->deep("svgBlip")) file = picture(svg->at("r:embed"));
            if (file.empty()) file = picture(b->has("r:embed") ? b->at("r:embed") : b->at("embed"));
        } else if (const Node* v = d.deep("imagedata")) {
            file = picture(v->at("id"));
            if (alt.empty()) alt = v->at("title");
            for (const Node* s = d.deep("shape"); s; s = nullptr) w = points(s->at("style"), "width:"), h = points(s->at("style"), "height:");
        } else if (d.deep("chart")) { p.words.add("[A chart: open this file in Word to see it]"); return; }
        else return;
        if (!file.empty()) p.words.raw(picture_tag(file, alt, w, h), p.link);
        else p.words.add("[" + (alt.empty() ? std::string("A picture of a kind that can't be shown here") : alt) + "]");
    }
    [[nodiscard]] static double points(const std::string& css, std::string_view name) {
        const auto i = css.find(name);
        if (i == css.npos) return 0;
        const char* s = css.c_str() + i + name.size();
        char* e = nullptr;
        const double v = std::strtod(s, &e);
        return std::string_view(e).starts_with("in") ? v * 96 : std::string_view(e).starts_with("pt") ? v * 96 / 72 : 0;
    }

    // ── paragraphs ──────────────────────────────────────────────────────
    std::map<std::string, std::string> marks;   // a bookmark -> the heading it is at, as a link to it is written
    [[nodiscard]] std::string to_mark(const std::string& name) const { const auto it = marks.find(name); return it == marks.end() ? std::string() : "#" + it->second; }

    void inline_(const Node& in, Para& p) {
        if (++depth > 100) { --depth; return; }
        for (const Node& k : in) {
            const auto is = xml::local(k.name);
            if (is == "r") run(k, p);
            else if (is == "hyperlink") {
                const std::string was = p.link;
                if (const auto it = links.find(k.at("r:id")); k.has("r:id") && it != links.end()) p.link = it->second.target + (k.has("anchor") ? "#" + k.at("anchor") : "");
                else if (k.has("anchor")) p.link = to_mark(k.at("anchor"));
                inline_(k, p);
                p.link = was;
            } else if (is == "ins" || is == "moveTo") {
                const bool was = std::exchange(p.fresh, true);
                changes = true;
                inline_(k, p);
                p.fresh = was;
            } else if (is == "del" || is == "moveFrom") {
                const bool was = std::exchange(p.gone, true);
                changes = true;
                inline_(k, p);
                p.gone = was;
            } else if (is == "oMath") { if (const auto t = omml(k); !t.empty()) p.words.raw("$" + t + "$"); }
            else if (is == "oMathPara") {
                for (const Node& m : k) if (m.is("oMath")) if (const auto t = omml(m); !t.empty()) p.formulas.push_back(t);
            } else if (is == "sdt") { if (const Node* c = k.child("sdtContent")) inline_(*c, p); }
            else if (is == "fldSimple" || is == "smartTag" || is == "customXml" || is == "dir" || is == "bdo") inline_(k, p);
            else if (is == "AlternateContent") alternate(k, p);
        }
        --depth;
    }

    std::string listing;   // paragraphs of code, one after the other
    void end_listing(Page& page) { if (!listing.empty()) page.code(std::exchange(listing, {})); }

    void paragraph(const Node& n, Page& page) {
        const Node* const props = n.child("pPr");
        const Style* s = style(props && props->child("pStyle") ? props->value("pStyle") : plain);
        static const Style kNone;
        if (!s) s = &kNone;
        if (s->contents) return;   // the pages are elsewhere here, and the outline has the headings
        if (props && unseen(props->child("rPr"))) return;
        Para p;
        p.style = s->runs;
        int heading = s->heading;
        if (props && props->child("outlineLvl")) heading = number(props->value("outlineLvl"), 9) + 1;
        if (s->title) heading = 1;
        if (heading > 6) heading = heading >= 10 ? 0 : 6;
        p.heading = heading > 0;
        if (s->code) p.style.code = false;
        inline_(n, p);
        const char where = props && props->child("jc") ? side(props->value("jc")) : s->side;
        if (props && toggle(*props, "pageBreakBefore").value_or(false)) end_listing(page), page.rule();

        std::string id = s->list;
        int level = s->level;
        if (props && props->child("numPr")) {
            if (props->child("numPr/numId")) id = props->value("numPr/numId");
            if (props->child("numPr/ilvl")) level = number(props->value("numPr/ilvl"));
        }
        level = std::clamp(level, 0, 8);
        const bool code = s->code || (!heading && id.empty() && p.words.all_code());
        if (code) {
            if (!p.words.empty() || !listing.empty()) (listing += p.words.plain()) += '\n';
        } else {
            end_listing(page);
            std::optional<std::string> label;
            if (!id.empty() && id != "0" && (!p.words.empty() || !p.formulas.empty())) label = lists.next(id, level);
            const bool words = !p.words.empty();
            std::string md = p.words.take();
            if (words) {
                if (heading) page.heading(heading, label && !label->empty() ? escaped(*label) + " " + md : md);
                else if (label) page.item(level, *label, md);
                else page.paragraph(md, where, s->quote ? 1 : 0);
            } else if (!trimmed(md).empty() && md.find_first_not_of("\u2003 ") != md.npos) page.paragraph(md, where);
        }
        for (const auto& f : p.formulas) page.block("$$\n" + f + "\n$$");
        for (const auto& [text, kind] : p.boxes) page.block(under(text, "> "));
        for (const Node* c : std::exchange(said, {})) remark(*c, page);
        if (p.breaks) end_listing(page), page.rule();
        if (props && props->child("sectPr") && props->value("sectPr/type") != "continuous") page.rule();
    }
    void remark(const Node& c, Page& page) {
        Page in;
        blocks(c, in);
        const std::string who = c.at("author");
        page.block("> [!NOTE]\n> **" + escaped(who.empty() ? "Comment" : who) + "** " + escaped(c.at("date").substr(0, 10)) + "\n>\n" + under(in.take(), "> "));
    }

    void table(const Node& t, Page& page) {
        Rows rows;
        std::string align;
        std::vector<std::vector<std::size_t>> from;   // which row a merged cell began in
        std::size_t cells = 0;
        for (const Node& r0 : t) {
            const Node* r = &r0;
            if (r0.is("sdt")) r = r0.child("sdtContent/tr");
            if (!r || !r->is("tr")) continue;
            std::vector<std::string> row(static_cast<std::size_t>(std::clamp(number(r->value("trPr/gridBefore")), 0, 200)));
            for (const Node& c0 : *r) {
                const Node* c = c0.is("sdt") ? c0.child("sdtContent/tc") : &c0;
                if (!c || !c->is("tc") || row.size() > 256 || ++cells > 2'000'000) continue;
                const Node* merge = c->child("tcPr/vMerge");
                std::string in;
                if (!merge || merge->at("val") == "restart") {
                    Page cell(true);
                    const std::string kept_listing = std::exchange(listing, {});
                    blocks(*c, cell);
                    listing = kept_listing;
                    in = cell.take();
                }
                if (rows.size() < 2 && align.size() == row.size()) { const Node* p1 = c->child("p/pPr"); align += p1 && side(p1->value("jc")) ? side(p1->value("jc")) : 'l'; }
                else if (rows.size() == 1 && row.size() < align.size()) { const Node* p1 = c->child("p/pPr"); align[row.size()] = p1 && side(p1->value("jc")) ? side(p1->value("jc")) : 'l'; }
                row.push_back(std::move(in));
                for (int span = std::clamp(number(c->value("tcPr/gridSpan"), 1), 1, 200); span > 1; --span) row.emplace_back();
            }
            rows.push_back(std::move(row));
        }
        if (rows.size() == 1 && rows[0].size() == 1) { page.block("> " + rows[0][0]); return; }   // one cell: a frame around words
        page.table(std::move(rows), align);
    }

    void blocks(const Node& in, Page& page) {
        if (++depth > 100) { --depth; return; }
        for (const Node& k : in) {
            const auto is = xml::local(k.name);
            if (is == "p") paragraph(k, page);
            else if (is == "sect" || is == "sub-section") blocks(k, page);   // (Word 2003's)
            else if (is == "tbl") { end_listing(page); table(k, page); }
            else if (is == "sdt") {
                if (k.value("sdtPr/docPartObj/docPartGallery") == "Table of Contents") continue;
                if (const Node* c = k.child("sdtContent")) blocks(*c, page);
            } else if (is == "customXml" || is == "ins" || is == "moveTo") blocks(k, page);
            else if (is == "oMathPara" || is == "oMath") { if (const auto t = omml(k); !t.empty()) page.block("$$\n" + t + "\n$$"); }
            else if (is == "altChunk") page.paragraph("*Part of this document is another file inside it.*");
        }
        end_listing(page);
        --depth;
    }

    /// Where the bookmarks are: a link to one goes to the heading it is at, or the last before it.
    void find_marks(const Node& in, std::map<std::string, int>& seen, std::string& last) {
        if (++depth > 100) { --depth; return; }
        for (const Node& k : in) {
            if (k.is("p")) {
                const Style* s = style(k.value("pPr/pStyle"));
                if (s && (s->heading || s->title)) {
                    std::string slug;
                    for (const char c : lower(trimmed(k.all_text()))) { if (c == ' ') slug += '-'; else if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || static_cast<unsigned char>(c) >= 0x80) slug += c; }
                    const int again = seen[slug]++;
                    last = again ? slug + "-" + std::to_string(again) : slug;
                }
                for (const Node& b : k) if (b.is("bookmarkStart") && !last.empty()) marks.emplace(b.at("name"), last);
            } else if (k.is("bookmarkStart")) { if (!last.empty()) marks.emplace(k.at("name"), last); }
            else if (!k.name.empty() && !k.is("sectPr")) find_marks(k, seen, last);
        }
        --depth;
    }
};

} // namespace

std::string docx(const Zip& z, Pictures& pictures) {
    const std::string main = main_part(z, "word/document.xml");
    const xml::Tree doc(z.read(main));
    const Node* const body = doc.root().child("document/body");
    if (!body) throw Trouble("This Word document is damaged: its text can't be found.");
    Reader r{z, pictures, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, false, 0, {}, {}};
    r.links = relations(z, main);
    const auto part = [&](std::string_view type) { const std::string p = related(r.links, type); return std::make_unique<xml::Tree>(p.empty() ? std::string() : z.read(p)); };
    const auto styles = part("styles"), numbers = part("numbering"), foot = part("footnotes"), end = part("endnotes"), said = part("comments");
    r.read_styles(styles->root());
    read_lists(numbers->root(), r.lists);
    const auto collect = [](const xml::Tree& t, std::string_view outer, std::string_view each, std::map<std::string, const Node*>& to) {
        if (const Node* all = t.root().child(outer))
            for (const Node& n : *all) if (n.is(each) && (!n.has("type") || n.at("type") == "normal")) to.emplace(n.at("id"), &n);
    };
    collect(*foot, "footnotes", "footnote", r.foot);
    collect(*end, "endnotes", "endnote", r.end);
    collect(*said, "comments", "comment", r.comment);
    std::map<std::string, int> seen;
    std::string last;
    r.find_marks(*body, seen, last);

    Page page;
    r.blocks(*body, page);
    std::string out = page.take();
    // the notes have links and pictures of their own
    const auto own = r.links;
    for (std::size_t i = 0; i < r.notes.size() && i < 100000; ++i) {
        const auto [name, n] = r.notes[i];
        const std::string p = related(own, name[0] == 'e' ? "endnotes" : "footnotes");
        r.links = relations(z, p);
        Page in;
        r.blocks(*n, in);
        std::string t = under(in.take(), "    ");
        t.erase(0, t.find_first_not_of(' '));
        out += "\n[^" + name + "]: " + (t.empty() ? "\u00a0\n" : t);
    }
    if (r.changes) out = "> [!NOTE]\n> This document has changes nobody has accepted yet: what was added is <u>underlined</u>, what was taken out is ~~struck through~~.\n\n" + out;
    return out;
}

std::string word_xml(std::string_view bytes, Pictures& pictures) {
    const xml::Tree doc{std::string(bytes)};
    const Node* const all = doc.root().child("wordDocument");
    const Node* const body = all ? all->child("body") : nullptr;
    if (!body) throw Trouble("This Word document is damaged: its text can't be found.");
    const Zip none{Bytes{}};
    Reader r{none, pictures, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, false, 0, {}, {}};
    r.read_styles(*all);
    Page page;
    r.blocks(*body, page);
    return page.take();
}

} // namespace eemacs::office
