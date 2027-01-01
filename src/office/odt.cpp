// eemacs::office — OpenDocument text (.odt, .ott, and .fodt, the same in one XML file).

#include "formula.hpp"
#include "kinds.hpp"
#include "parts.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace eemacs::office {

namespace {

using xml::Node;

/// "2.5cm" in pixels.
[[nodiscard]] double pixels(const std::string& s) {
    char* e = nullptr;
    const double v = std::strtod(s.c_str(), &e);
    const std::string_view unit(e);
    return unit == "cm" ? v * 96 / 2.54 : unit == "mm" ? v * 96 / 25.4 : unit == "in" ? v * 96 : unit == "pt" ? v * 96 / 72 : unit == "px" ? v : 0;
}

struct Style {
    std::string parent, shown;   // `shown`: the name a person sees
    std::optional<bool> bold, italic, strike, under, code, mark;
    std::optional<int>  lift;
    char side = 0;
    bool breaks = false;         // a new page begins with it
    std::string list;
};
struct ListStyle { std::array<std::string, 10> format{}, before{}, after{}; std::array<int, 10> start{}; };

struct Reader {
    const Zip* z;
    Pictures&  pictures;
    std::map<std::string, Style>     styles;
    std::map<std::string, ListStyle> lists;
    std::map<std::string, std::string> marks;
    std::vector<std::pair<std::string, std::string>> notes;
    std::vector<std::string> remarks;
    std::set<std::string> taken_out;
    std::map<std::string, const Node*> gone;   // text that was deleted, by the change's name
    std::string listing;
    bool changes = false, fresh = false;
    int  depth = 0;

    // ── styles ──────────────────────────────────────────────────────────
    void read_styles(const Node& root) {
        for (const Node& top : root)
            for (const Node& part : top) {
                if (!part.is("styles") && !part.is("automatic-styles")) continue;
                for (const Node& s : part) {
                    if (s.is("list-style")) { list_style(s); continue; }
                    if (!s.is("style")) continue;
                    Style t;
                    t.parent = s.at("parent-style-name");
                    t.shown = lower(s.has("display-name") ? s.at("display-name") : s.at("style:name"));
                    t.list = s.at("list-style-name");
                    if (const Node* p = s.child("paragraph-properties")) {
                        const std::string a = p->at("text-align");
                        t.side = a == "center" ? 'c' : a == "end" || a == "right" ? 'r' : a.empty() ? '\0' : 'l';
                        t.breaks = p->at("break-before") == "page";
                    }
                    if (const Node* p = s.child("text-properties")) {
                        if (p->has("fo:font-weight")) { const auto w = p->at("fo:font-weight"); t.bold = w == "bold" || std::atoi(w.c_str()) >= 600; }
                        if (p->has("fo:font-style")) t.italic = p->at("fo:font-style") != "normal";
                        if (p->has("text-line-through-style")) t.strike = p->at("text-line-through-style") != "none";
                        if (p->has("text-underline-style")) t.under = p->at("text-underline-style") != "none";
                        if (p->has("fo:background-color")) t.mark = p->at("fo:background-color") != "transparent" && p->at("fo:background-color") != "#ffffff";
                        if (p->has("text-position")) { const auto v = p->at("text-position"); t.lift = v.starts_with("super") ? 1 : v.starts_with("sub") || v.starts_with("-") ? -1 : std::atoi(v.c_str()) > 0 ? 1 : 0; }
                        const std::string font = p->at("style:font-name") + p->at("fo:font-family");
                        if (!font.empty()) t.code = font.contains("Mono") || font.contains("Courier") || font.contains("Consolas") || font.contains("Fixed");
                    }
                    styles[s.at("style:name")] = std::move(t);
                }
            }
    }
    void list_style(const Node& s) {
        ListStyle l;
        for (const Node& k : s) {
            const auto i = static_cast<std::size_t>(std::clamp(std::atoi(k.at("level").c_str()), 1, 10) - 1);
            if (!k.is("list-level-style-number")) continue;
            const std::string f = k.at("num-format");
            l.format[i] = f == "a" ? "lowerLetter" : f == "A" ? "upperLetter" : f == "i" ? "lowerRoman" : f == "I" ? "upperRoman" : f.empty() ? "" : "decimal";
            l.before[i] = k.at("num-prefix");
            l.after[i] = k.at("num-suffix");
            l.start[i] = k.has("start-value") ? std::atoi(k.at("start-value").c_str()) : 1;
        }
        lists[s.at("style:name")] = std::move(l);
    }
    /// A style with all it takes from its parents.
    [[nodiscard]] Style whole(const std::string& name) const {
        Style out;
        std::string at = name;
        for (int i = 0; i < 12 && !at.empty(); ++i) {
            const auto it = styles.find(at);
            if (it == styles.end()) { out.shown += " " + lower(at); break; }
            const Style& s = it->second;
            const auto put = [](auto& mine, const auto& theirs) { if (!mine) mine = theirs; };
            put(out.bold, s.bold), put(out.italic, s.italic), put(out.strike, s.strike), put(out.under, s.under), put(out.code, s.code), put(out.mark, s.mark), put(out.lift, s.lift);
            if (!out.side) out.side = s.side;
            if (out.list.empty()) out.list = s.list;
            if (i == 0) out.breaks = s.breaks;
            out.shown += " " + s.shown;
            at = s.parent;
        }
        return out;
    }
    void over(Look& l, const std::string& name) const {
        const Style s = whole(name);
        if (s.bold) l.bold = *s.bold;
        if (s.italic) l.italic = *s.italic;
        if (s.strike) l.strike = *s.strike;
        if (s.under) l.under = *s.under;
        if (s.mark) l.mark = *s.mark;
        if (s.lift) l.lift = *s.lift;
        if (s.code) l.code = *s.code;
        if (s.shown.contains("source") || s.shown.contains("teletype")) l.code = true;
        if (s.shown.contains("strong")) l.bold = true;
        if (s.shown.contains("emphasis") && !s.shown.contains("strong")) l.italic = true;
    }

    // ── words ───────────────────────────────────────────────────────────
    struct Para { Words words; std::vector<std::string> formulas, boxes; };

    void inline_(const Node& in, Para& p, const Look& look) {
        if (++depth > 100) { --depth; return; }
        for (const Node& k : in) {
            Look l = look;
            if (fresh) l.under = true;
            if (k.name.empty()) {   // spaces and line ends in the file are one space
                std::string t;
                for (const char c : k.own_text()) { const bool gap = c == '\n' || c == '\t' || c == ' ' || c == '\r'; if (!gap) t += c; else if (t.empty() || t.back() != ' ') t += ' '; }
                p.words.add(t, l);
                continue;
            }
            const auto is = xml::local(k.name);
            if (is == "span") { over(l, k.at("text:style-name")); inline_(k, p, l); }
            else if (is == "a") { l.link = to(k.at("href")); l.under = false; inline_(k, p, l); }
            else if (is == "s") p.words.add(std::string(static_cast<std::size_t>(std::clamp(k.has("c") ? std::atoi(k.at("c").c_str()) : 1, 1, 1000)), ' '), l);
            else if (is == "tab") p.words.add("\t", l);
            else if (is == "line-break") p.words.add("\n", l);
            else if (is == "note") note(k, p);
            else if (is == "annotation") remark(k);
            else if (is == "frame") frame(k, p, l);
            else if (is == "change-start") { if (!gone.contains(k.at("change-id"))) fresh = changes = true; }
            else if (is == "change-end") fresh = false;
            else if (is == "change") removed(k.at("change-id"), p);
            else if (is == "ruby") { if (const Node* b = k.child("ruby-base")) inline_(*b, p, l); }
            else if (is == "custom-shape" || is == "text-box") { Page box; blocks(k, box); if (!box.empty()) p.boxes.push_back(box.take()); }
            else if (is == "g") inline_(k, p, l);
            else if (is != "bookmark" && is != "bookmark-start" && is != "bookmark-end" && is != "soft-page-break" && is != "annotation-end" && is != "tracked-changes" && is != "title" && is != "desc") inline_(k, p, l);
        }
        --depth;
    }
    [[nodiscard]] std::string to(std::string href) const {
        if (!href.starts_with('#')) return href;
        href.erase(0, 1);
        if (const auto bar = href.find("|"); bar != href.npos) href.resize(bar);   // "Heading|outline"
        const auto it = marks.find(href);
        return it == marks.end() ? std::string() : "#" + it->second;
    }
    void removed(const std::string& id, Para& p) {
        const auto it = gone.find(id);
        if (it == gone.end()) return;
        changes = true;
        Look l;
        l.strike = true;
        bool first = true;
        for (const Node& k : *it->second) if (k.is("p") || k.is("h")) { if (!first) p.words.add(" \u00b6 ", l); first = false; p.words.add(k.all_text(), l); }
    }
    void note(const Node& n, Para& p) {
        const std::string id = std::to_string(notes.size() + 1);
        p.words.raw("[^" + id + "]");
        notes.emplace_back(id, "");
        const auto at = notes.size() - 1;
        if (const Node* b = n.child("note-body")) { Page in; const auto was = std::exchange(listing, {}); blocks(*b, in); listing = was; notes[at].second = in.take(); }
    }
    void remark(const Node& n) {
        Page in;
        blocks(n, in);
        const Node* who = n.child("creator"); const Node* when = n.child("date");
        remarks.push_back("> [!NOTE]\n> **" + escaped(who ? who->all_text() : "Comment") + "** " + escaped(when ? when->all_text().substr(0, 10) : "") + "\n>\n" + under(in.take(), "> "));
    }
    void frame(const Node& f, Para& p, const Look& l) {
        const Node* desc = f.child("desc"); if (!desc) desc = f.child("title");
        const std::string alt = desc ? desc->all_text() : "";
        if (const Node* o = f.child("object")) {
            std::string tex;
            if (const Node* m = o->child("math")) tex = mathml(*m);
            else if (z && o->has("href")) { const xml::Tree t(z->read(beside("content.xml", o->at("href")) + "/content.xml")); if (const Node* in = t.root().child("math")) tex = mathml(*in); }
            if (!tex.empty()) { p.words.raw("$" + tex + "$"); return; }
        }
        if (const Node* b = f.child("text-box")) { Page box; blocks(*b, box); if (!box.empty()) p.boxes.push_back(box.take()); return; }
        for (const Node& i : f) {
            if (!i.is("image")) continue;
            const Node* data = i.child("binary-data");
            const std::string href = i.at("href");
            const std::string file = pictures.keep(data ? base64(data->all_text()) : z && !href.contains("://") ? z->read(beside("content.xml", href)) : std::string());
            if (file.empty()) continue;
            p.words.raw(picture_tag(file, alt, pixels(f.at("svg:width")), pixels(f.at("svg:height"))), l.link);
            return;
        }
        if (f.child("image")) p.words.add("[" + (alt.empty() ? std::string("A picture of a kind that can't be shown here") : alt) + "]");
    }

    // ── blocks ──────────────────────────────────────────────────────────
    void end_listing(Page& page) { if (!listing.empty()) page.code(std::exchange(listing, {})); }
    void after(Para& p, Page& page) {
        for (const auto& b : p.boxes) page.block(under(b, "> "));
        for (const auto& r : std::exchange(remarks, {})) page.block(r);
    }
    void paragraph(const Node& n, Page& page, const std::optional<std::string>& label = {}, int level = 0) {
        const Style s = whole(n.at("style-name"));
        Para p;
        Look l;
        const bool title = s.shown.starts_with(" title") || s.shown.ends_with(" title"), heading = n.is("h") || title;
        const bool code = s.shown.contains("preformatted") || s.shown.contains("source code");
        if (!code) { l.bold = s.bold.value_or(false) && !heading; l.italic = s.italic.value_or(false); l.code = s.code.value_or(false); l.strike = s.strike.value_or(false); }
        inline_(n, p, l);
        if (s.breaks) end_listing(page), page.rule();
        if (!heading && !label && (code || p.words.all_code())) { if (!p.words.empty() || !listing.empty()) (listing += p.words.plain()) += '\n'; after(p, page); return; }
        end_listing(page);
        const bool words = !p.words.empty();
        const std::string md = p.words.take();
        if (words && heading) page.heading(title ? 1 : std::max(1, std::atoi(n.at("outline-level").c_str())), md);
        else if (words && label) page.item(level, *label, md);
        else if (!trimmed(md).empty()) page.paragraph(md, s.side, s.shown.contains("quot") ? 1 : 0);
        after(p, page);
    }
    std::map<std::string, std::array<int, 10>> counts;
    void list(const Node& n, Page& page, int level, const std::string& of) {
        if (++depth > 100) { --depth; return; }
        const std::string name = n.has("style-name") ? n.at("style-name") : of;
        const auto it = lists.find(name);
        const auto l = static_cast<std::size_t>(std::min(level, 9));
        auto& count = counts[name];
        if (n.at("continue-numbering") != "true" && !n.has("continue-list")) count[l] = it != lists.end() ? it->second.start[l] - 1 : 0;
        for (const Node& i : n) {
            const bool header = i.is("list-header");
            if (!i.is("list-item") && !header) continue;
            if (i.has("start-value")) count[l] = std::atoi(i.at("start-value").c_str()) - 1;
            bool first = !header;
            for (const Node& k : i) {
                if (k.is("list")) list(k, page, level + 1, name);
                else if ((k.is("p") || k.is("h")) && first) {
                    std::string label;
                    if (it != lists.end() && !it->second.format[l].empty()) label = it->second.before[l] + numeral(++count[l], it->second.format[l]) + it->second.after[l];
                    if (k.is("h")) paragraph(k, page); else paragraph(k, page, label, level);
                    first = false;
                } else if (k.is("p") || k.is("h")) {   // more of the same item
                    Para p;
                    inline_(k, p, {});
                    if (!p.words.empty()) page.more(p.words.take());
                    after(p, page);
                }
            }
        }
        --depth;
    }
    void table(const Node& t, Page& page) {
        Rows rows;
        std::size_t cells = 0;
        const auto take = [&](const Node& r) {
            std::vector<std::string> row;
            for (const Node& c : r) {
                if (!c.is("table-cell") && !c.is("covered-table-cell")) continue;
                Page in(true);
                const auto was = std::exchange(listing, {});
                blocks(c, in);
                listing = was;
                const std::string s = in.take();
                const int times = std::clamp(std::atoi(c.at("number-columns-repeated").c_str()), 1, s.empty() ? 256 : 1000);
                for (int i = 0; i < times && row.size() < 256 && ++cells < 2'000'000; ++i) row.push_back(s);
            }
            const int times = std::clamp(std::atoi(r.at("number-rows-repeated").c_str()), 1, 1000);
            for (int i = 0; i < times && cells < 2'000'000; ++i) rows.push_back(row), cells += row.size();
        };
        const auto walk = [&](const auto& self, const Node& in, int deep) -> void {
            for (const Node& r : in) if (r.is("table-row")) take(r); else if (deep < 5 && (r.is("table-header-rows") || r.is("table-rows") || r.is("table-row-group"))) self(self, r, deep + 1);
        };
        walk(walk, t, 0);
        page.table(std::move(rows));
    }
    void blocks(const Node& in, Page& page) {
        if (++depth > 100) { --depth; return; }
        for (const Node& k : in) {
            const auto is = xml::local(k.name);
            if (is == "p" || is == "h") paragraph(k, page);
            else if (is == "list") { end_listing(page); list(k, page, 0, ""); }
            else if (is == "table") { end_listing(page); table(k, page); }
            else if (is == "section" || is == "index-body" || is == "numbered-paragraph" || is == "bibliography") blocks(k, page);
            else if (is == "frame" || is == "custom-shape" || is == "g") { Para p; if (is == "frame") frame(k, p, {}); else inline_(k, p, {}); page.paragraph(p.words.take()); after(p, page); }
            else if (is == "change-start") { if (!gone.contains(k.at("change-id"))) fresh = changes = true; }
            else if (is == "change-end") fresh = false;
            else if (is == "change") { Para p; removed(k.at("change-id"), p); page.paragraph(p.words.take()); }
        }
        end_listing(page);
        --depth;
    }
    void find_marks(const Node& in, std::map<std::string, int>& seen, std::string& last) {
        if (++depth > 100) { --depth; return; }
        for (const Node& k : in) {
            if (k.is("tracked-changes")) {
                for (const Node& c : k) if (const Node* d = c.child("deletion")) gone.emplace(c.has("xml:id") ? c.at("xml:id") : c.at("text:id"), d);
                continue;
            }
            if (k.is("h")) {
                std::string slug;
                const std::string words = trimmed(k.all_text());
                for (const char c : lower(words)) { if (c == ' ') slug += '-'; else if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || static_cast<unsigned char>(c) >= 0x80) slug += c; }
                const int again = seen[slug]++;
                last = again ? slug + "-" + std::to_string(again) : slug;
                marks.emplace(words, last);
            }
            if ((k.is("bookmark") || k.is("bookmark-start")) && !last.empty()) marks.emplace(k.at("text:name"), last);
            if (!k.name.empty()) find_marks(k, seen, last);
        }
        --depth;
    }
    [[nodiscard]] std::string all(const Node& body) {
        std::map<std::string, int> seen;
        std::string last;
        find_marks(body, seen, last);
        Page page;
        blocks(body, page);
        std::string out = page.take();
        for (std::size_t i = 0; i < notes.size(); ++i) {
            std::string t = under(notes[i].second, "    ");
            t.erase(0, t.find_first_not_of(' '));
            out += "\n[^" + notes[i].first + "]: " + (t.empty() ? "\u00a0\n" : t);
        }
        if (changes) out = "> [!NOTE]\n> This document has changes nobody has accepted yet: what was added is <u>underlined</u>, what was taken out is ~~struck through~~.\n\n" + out;
        return out;
    }
};

[[nodiscard]] Reader reader(const Zip* z, Pictures& p) { return {z, p, {}, {}, {}, {}, {}, {}, {}, {}, false, false, 0, {}}; }

} // namespace

std::string odt(const Zip& z, Pictures& pictures) {
    if (z.read("META-INF/manifest.xml").contains("encryption-data")) throw Trouble("This document is locked with a password.");
    const xml::Tree styles(z.read("styles.xml")), doc(z.read("content.xml"));
    const Node* const body = doc.root().child("document-content/body/text");
    if (!body) throw Trouble("This document is damaged: its text can't be found.");
    Reader r = reader(&z, pictures);
    r.read_styles(styles.root());
    r.read_styles(doc.root());
    return r.all(*body);
}
std::string odp(const Zip& z, Pictures& pictures) {
    if (z.read("META-INF/manifest.xml").contains("encryption-data")) throw Trouble("This document is locked with a password.");
    const xml::Tree styles(z.read("styles.xml")), doc(z.read("content.xml"));
    const Node* const show = doc.root().child("document-content/body/presentation");
    if (!show) throw Trouble("This document is damaged: its slides can't be found.");
    Reader r = reader(&z, pictures);
    r.read_styles(styles.root());
    r.read_styles(doc.root());
    std::string out;
    int n = 0;
    for (const Node& slide : *show) {
        if (!slide.is("page") || n >= 5000) continue;
        std::string title;
        Page page, notes;
        for (const Node& f : slide) {
            if (f.is("notes")) { for (const Node& k : f) if (const Node* b = k.child("text-box")) r.blocks(*b, notes); continue; }
            if (!f.is("frame") && !f.is("custom-shape") && !f.is("g")) continue;
            const Node* const box = f.child("text-box");
            if (f.at("presentation:class") == "title" && box && title.empty()) { title = trimmed(box->all_text()); continue; }
            if (box) r.blocks(*box, page);
            else if (const Node* t = f.child("table")) r.table(*t, page);
            else if (f.is("custom-shape")) r.blocks(f, page);
            else { Reader::Para p; if (f.is("frame")) r.frame(f, p, {}); else r.inline_(f, p, {}); page.paragraph(p.words.take()); r.after(p, page); }
        }
        ++n;
        out += slide_shown(n, escaped(title), page.take(), notes.take(), false);
    }
    return out;
}
std::string flat_odt(const Source& s) {
    const xml::Tree doc{std::string(text(s.bytes))};
    const Node* const body = doc.root().child("document/body/text");
    if (!body) throw Trouble("This document is damaged: its text can't be found.");
    Reader r = reader(nullptr, s.pictures);
    r.read_styles(doc.root());
    return r.all(*body);
}

} // namespace eemacs::office
