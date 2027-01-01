// eemacs::office — PowerPoint's slides (.pptx): each is a part of the page, under its title.

#include "formula.hpp"
#include "kinds.hpp"
#include "parts.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace eemacs::office {

namespace {

using xml::Node;
using Links = std::map<std::string, Relation>;

struct Slide {
    const Zip&   z;
    Pictures&    pictures;
    const Links& links;
    std::string  title;
    Page         page;

    [[nodiscard]] std::string words(const Node& p) const {
        Words w;
        for (const Node& r : p) {
            if (r.is("br")) { w.add("\n"); continue; }
            if (r.is("m") || r.is("oMath") || r.is("oMathPara")) { if (const Node* m = r.is("oMath") ? &r : r.deep("oMath")) w.raw("$" + omml(*m) + "$"); continue; }
            if (!r.is("r") && !r.is("fld")) continue;
            Look l;
            if (const Node* f = r.child("rPr")) {
                const auto on = [&](const char* a) { const auto v = f->at(a); return v == "1" || v == "true"; };
                l.bold = on("b"), l.italic = on("i");
                l.strike = f->has("strike") && f->at("strike") != "noStrike";
                l.lift = std::clamp(std::atoi(f->at("baseline").c_str()), -1, 1);
                const std::string font = f->value("latin", "typeface");
                l.code = font.contains("Mono") || font.contains("Courier") || font.contains("Consolas");
                if (const auto it = links.find(f->value("hlinkClick", "r:id")); it != links.end() && it->second.outside) l.link = it->second.target;
            }
            if (const Node* t = r.child("t")) w.add(t->all_text(), l);
        }
        return w.take();
    }
    /// `bullets`: its paragraphs are a list unless they say otherwise.
    void text(const Node& body, Page& to, bool bullets) const {
        std::vector<long> count(9, 0);
        for (const Node& p : body) {
            if (!p.is("p")) continue;
            const std::string md = words(p);
            if (trimmed(md).empty()) continue;
            const Node* f = p.child("pPr");
            const int level = f ? std::clamp(std::atoi(f->at("lvl").c_str()), 0, 8) : 0;
            const auto l = static_cast<std::size_t>(level);
            const Node* number = f ? f->child("buAutoNum") : nullptr;
            if (!number) count[l] = 0;
            std::fill(count.begin() + level + 1, count.end(), 0);
            if (number) {
                const long from = number->has("startAt") ? std::atol(number->at("startAt").c_str()) : 1;
                const std::string type = number->at("type");
                const std::string n = numeral(from + count[l]++, type.starts_with("alphaLc") ? "lowerLetter" : type.starts_with("alphaUc") ? "upperLetter" : type.starts_with("romanLc") ? "lowerRoman" : type.starts_with("romanUc") ? "upperRoman" : "decimal");
                to.item(level, (type.ends_with("ParenBoth") ? "(" : "") + n + (type.ends_with("Period") ? "." : type.contains("Paren") ? ")" : "."), md);
            } else if ((bullets && !(f && f->child("buNone"))) || (f && (f->child("buChar") || f->child("buBlip")))) to.item(level, "", md);
            else to.paragraph(md);
        }
    }
    void table(const Node& t) {
        Rows rows;
        for (const Node& r : t) {
            if (!r.is("tr") || rows.size() >= 5000) continue;
            rows.emplace_back();
            for (const Node& c : r) {
                if (!c.is("tc") || rows.back().size() >= 256) continue;
                Page in(true);
                if (const Node* b = c.child("txBody"); b && !c.has("hMerge") && !c.has("vMerge")) text(*b, in, false);
                rows.back().push_back(in.take());
            }
        }
        page.table(std::move(rows));
    }
    void shapes(const Node& tree) {
        for (const Node& s : tree) {
            const Node* about = s.first ? s.first->child("nvPr/ph") : nullptr;
            const std::string kind = about ? about->at("type") : "";
            if (s.is("grpSp")) shapes(s);
            else if (s.is("AlternateContent")) { if (const Node* c = s.child("Choice")) shapes(*c); }
            else if (s.is("sp")) {
                const Node* b = s.child("txBody");
                if (!b || kind == "sldNum" || kind == "dt" || kind == "ftr") continue;
                if ((kind == "title" || kind == "ctrTitle") && title.empty()) {
                    for (const Node& p : *b) if (p.is("p")) { const auto w = trimmed(words(p)); if (!w.empty()) title += (title.empty() ? "" : " ") + w; }
                } else text(*b, page, about && (kind.empty() || kind == "body" || kind == "obj"));
            } else if (s.is("graphicFrame")) {
                if (const Node* t = s.deep("tbl")) table(*t);
                else if (const Node* d = s.first ? s.first->child("cNvPr") : nullptr; d && s.deep("chart")) page.paragraph("*A chart: " + escaped(d->at("descr").empty() ? d->at("name") : d->at("descr")) + "*");
            } else if (s.is("pic")) {
                const Node* b = s.deep("blip");
                const auto it = links.find(b ? b->at("r:embed") : "");
                if (it == links.end() || it->second.outside) continue;
                const Node* d = s.first ? s.first->child("cNvPr") : nullptr;
                const std::string alt = d ? d->at("descr") : "", file = pictures.keep(z.read(it->second.target));
                const Node* e = s.child("spPr/xfrm/ext");
                if (file.empty()) page.paragraph("*" + escaped(alt.empty() ? "A picture of a kind that can't be shown here" : alt) + "*");
                else page.picture(file, alt, e ? std::atof(e->at("cx").c_str()) / 9525 : 0, e ? std::atof(e->at("cy").c_str()) / 9525 : 0);
            }
        }
    }
};

} // namespace

std::string pptx(const Zip& z, Pictures& pictures) {
    const std::string main = main_part(z, "ppt/presentation.xml");
    const Links all = relations(z, main);
    const xml::Tree show(z.read(main));
    const Node* const list = show.root().child("presentation/sldIdLst");
    std::string out;
    int n = 0;
    if (list) for (const Node& id : *list) {
        const auto it = all.find(id.at("r:id"));
        if (it == all.end() || !z.has(it->second.target) || n >= 5000) continue;
        const Links links = relations(z, it->second.target);
        const xml::Tree t(z.read(it->second.target));
        const Node* const slide = t.root().child("sld");
        Slide s{z, pictures, links, {}, Page()};
        if (const Node* tree = slide ? slide->child("cSld/spTree") : nullptr) s.shapes(*tree);
        ++n;
        Page notes;
        if (const std::string part = related(links, "notesSlide"); !part.empty()) {
            const xml::Tree said(z.read(part));
            const Links theirs = relations(z, part);
            const Slide in{z, pictures, theirs, {}, Page()};
            if (const Node* tree = said.root().child("notes/cSld/spTree"))
                for (const Node& k : *tree) if (const Node* ph = k.first ? k.first->child("nvPr/ph") : nullptr; ph && ph->at("type") == "body") if (const Node* b = k.child("txBody")) in.text(*b, notes, false);
        }
        out += slide_shown(n, s.title, s.page.take(), notes.take(), slide && slide->at("show") == "0");
    }
    return out;
}

std::string slide_shown(int n, const std::string& title, const std::string& body, const std::string& notes, bool hidden) {
    Page p;
    p.heading(1, title.empty() ? "Slide " + std::to_string(n) : title);
    if (!title.empty() || hidden) p.block("<sub>Slide " + std::to_string(n) + (hidden ? ", hidden" : "") + "</sub>");
    p.block(body);
    if (!notes.empty()) p.fold("Speaker notes", notes);
    return (n > 1 ? "\n---\n\n" : "") + p.take();
}

} // namespace eemacs::office
