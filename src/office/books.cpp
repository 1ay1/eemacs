// eemacs::office — books: EPUB, whose chapters are web pages in a ZIP, and FB2, one XML file.

#include "formula.hpp"
#include "kinds.hpp"
#include "parts.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <map>
#include <utility>

namespace eemacs::office {

namespace {

using xml::Node;

/// A web page, or a part of a book that is written like one, as blocks.
struct Web {
    std::function<std::string(const std::string&)> to;        // where a link goes
    std::function<std::string(const std::string&)> picture;   // the file a picture is in, once kept
    std::string prefix;                                       // of its anchors: two chapters may use the same names
    Page        page{};
    int         depth = 0;
    bool        letter = false;                               // whose tables are mostly there to set things side by side

    static bool one_of(std::string_view s, std::initializer_list<std::string_view> all) { return std::ranges::find(all, s) != all.end(); }
    static bool is_block(const Node& n) {
        return one_of(xml::local(n.name), {"p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "dl", "table", "blockquote", "pre", "section", "article", "aside", "header", "footer", "main", "nav", "figure", "hr", "body", "center",
                                           "title", "subtitle", "epigraph", "poem", "stanza", "cite", "empty-line", "text-author", "annotation"});
    }
    [[nodiscard]] std::string anchor(const Node& n) const {
        const std::string id = letter ? "" : n.at("id").empty() ? n.is("a") ? n.at("name") : "" : n.at("id");
        return id.empty() ? "" : "<a id=\"" + address_name(prefix + id) + "\"></a>";
    }
    static std::string address_name(std::string s) { std::ranges::replace_if(s, [](char c) { return c == '"' || c == '<' || c == '>' || c == '&' || c == ' '; }, '-'); return s; }

    void words(const Node& in, Words& w, Look l) {
        if (++depth > 150) { --depth; return; }
        for (const Node& k : in) word(k, w, l);
        --depth;
    }
    void word(const Node& k, Words& w, Look l) {
        if (k.name.empty()) {
            std::string t;
            for (const char c : k.own_text()) { const bool gap = c == ' ' || c == '\n' || c == '\t' || c == '\r'; if (!gap) t += c; else if (t.empty() || t.back() != ' ') t += ' '; }
            w.add(t, l);
            return;
        }
        const auto is = xml::local(k.name);
        if (one_of(is, {"script", "style", "head", "template", "binary"}) || hidden(k)) return;
        if (letter && is_block(k) && !w.empty()) w.add("\n");
        if (const auto a = anchor(k); !a.empty()) w.raw(a);
        if (is == "br") { w.add("\n", l); return; }
        if (is == "img" || is == "image") {
            const std::string src = !k.at("src").empty() ? k.at("src") : k.at("href"), file = picture(src);
            if (!file.empty()) w.raw(picture_tag(file, k.at("alt"), std::atof(k.at("width").c_str())), l.link);
            else if (!k.at("alt").empty()) w.add("[" + k.at("alt") + "]", l);
            return;
        }
        if (is == "math") { w.raw((k.at("display") == "block" ? "$$" : "$") + mathml(k) + (k.at("display") == "block" ? "$$" : "$")); return; }
        if (one_of(is, {"b", "strong"})) l.bold = true;
        else if (one_of(is, {"i", "em", "emphasis", "cite", "dfn", "var"})) l.italic = true;
        else if (one_of(is, {"s", "strike", "del", "strikethrough"})) l.strike = true;
        else if (one_of(is, {"code", "tt", "kbd", "samp"})) l.code = true;
        else if (one_of(is, {"u", "ins"})) l.under = true;
        else if (is == "mark") l.mark = true;
        else if (is == "sup") l.lift = 1;
        else if (is == "sub") l.lift = -1;
        else if (is == "a" && !k.at("href").empty()) l.link = to(k.at("href"));
        words(k, w, l);
    }
    void end(Words& w, char side = 'l') { if (!w.empty()) page.paragraph(w.take(), side); }
    /// What an item, a quote or a cell holds, apart from the page around it.
    [[nodiscard]] std::string apart(const Node& n, bool cell) {
        Page was = std::exchange(page, Page(cell));
        blocks(n);
        std::string out = page.take();
        page = std::move(was);
        return out;
    }
    void list(const Node& n, int level) {
        if (++depth > 150) { --depth; return; }
        long at = n.has("start") ? std::atol(n.at("start").c_str()) : 1;
        for (const Node& i : n) {
            if (i.is("ul") || i.is("ol")) { list(i, level + 1); continue; }
            if (!i.is("li")) continue;
            Words w;
            if (const auto a = anchor(i); !a.empty()) w.raw(a);
            bool first = true;
            const auto put = [&] { if (w.empty()) return; if (first) page.item(level, n.is("ol") ? std::to_string(at) + "." : "", w.take()); else page.more(w.take()); first = false; };
            const auto walk = [&](const auto& self, const Node& in, int deep) -> void {
                for (const Node& k : in) {
                    if (k.is("ul") || k.is("ol")) { put(); list(k, level + 1); }
                    else if (is_block(k) && deep < 20) { put(); self(self, k, deep + 1); put(); }
                    else word(k, w, {});
                }
            };
            walk(walk, i, 0);
            put();
            ++at;
        }
        --depth;
    }
    /// Letters hold words for lists of letters, which nobody is meant to see in them.
    [[nodiscard]] bool hidden(const Node& k) const { std::string s; if (letter) for (const char c : lower(k.at("style"))) if (c != ' ') s += c; return s.contains("display:none"); }
    /// Does it say something in rows and columns? Else its cells are set one after the other.
    [[nodiscard]] static bool rows_in(const Node& t, int deep = 0) {
        int full = 0;
        for (const Node& r : t) {
            if (deep < 3 && one_of(xml::local(r.name), {"thead", "tbody", "tfoot"})) { if (rows_in(r, deep + 1)) return true; continue; }
            if (!r.is("tr")) continue;
            int cells = 0;
            for (const Node& c : r) { if (c.is("th")) return true; if (c.is("td") && !trimmed(c.all_text()).empty()) { if (c.deep("table")) return false; ++cells; } }
            if (cells > 1) ++full;
        }
        return full > 1;
    }
    void table(const Node& t) {
        Rows rows;
        const auto walk = [&](const auto& self, const Node& in, int deep) -> void {
            for (const Node& r : in) {
                if (r.is("tr") && rows.size() < 20000) {
                    std::vector<std::string> row;
                    for (const Node& c : r) {
                        if (!c.is("td") && !c.is("th")) continue;
                        row.push_back(apart(c, true));
                        for (int i = std::clamp(std::atoi(c.at("colspan").c_str()), 1, 100); i > 1; --i) row.emplace_back();
                    }
                    rows.push_back(std::move(row));
                } else if (deep < 3 && one_of(xml::local(r.name), {"thead", "tbody", "tfoot"})) self(self, r, deep + 1);
            }
        };
        walk(walk, t, 0);
        page.table(std::move(rows));
    }
    void blocks(const Node& in, int section = 1) {
        if (++depth > 150) { --depth; return; }
        Words w;
        const std::string how = in.at("class") + in.at("style") + in.at("align");
        const char side = in.is("center") || how.contains("center") ? 'c' : 'l';
        for (const Node& k : in) {
            if (!is_block(k)) { if (letter && one_of(xml::local(k.name), {"tbody", "thead", "tfoot", "tr", "td", "th"})) { end(w, side); blocks(k, section); } else word(k, w, {}); continue; }
            end(w, side);
            if (hidden(k)) continue;
            const auto is = xml::local(k.name);
            const std::string mark = anchor(k);
            if (is.size() == 2 && is[0] == 'h' && is[1] >= '1' && is[1] <= '6') { Words h; h.raw(mark); words(k, h, {}); page.heading(is[1] - '0', h.take()); continue; }
            if (is == "title" || is == "subtitle") {   // FB2's, whose lines are <p>s
                std::string all;
                for (const Node& p : k) { Words h; if (p.is("p")) words(p, h, {}); else word(p, h, {}); const auto t = trimmed(h.take()); if (!t.empty()) all += (all.empty() ? "" : ". ") + t; }
                page.heading(is == "title" ? section : section + 1, all);
                continue;
            }
            if (!mark.empty()) page.block(mark);
            if (is == "ul" || is == "ol") list(k, 0);
            else if (is == "table") { if (letter && !page.cell() && !rows_in(k)) blocks(k, section); else table(k); }
            else if (is == "hr" || is == "empty-line") { if (is == "hr") page.block("---"); }
            else if (is == "pre") page.code(k.all_text());
            else if (one_of(is, {"blockquote", "epigraph", "cite", "poem"})) page.block(under(apart(k, false), "> "));
            else if (is == "dl") { for (const Node& d : k) { Words t; words(d, t, {}); if (d.is("dt")) page.paragraph("**" + trimmed(t.take()) + "**"); else if (d.is("dd")) page.block("<dl><dd>\n\n" + t.take() + "\n\n</dd></dl>"); } }
            else if (is == "stanza") { for (const Node& v : k) { words(v, w, {}); w.add("\n"); } end(w); }
            else blocks(k, is == "section" ? section + 1 : section);
        }
        end(w, side);
        --depth;
    }
};

[[nodiscard]] std::string unescaped(std::string_view s) {   // "a%20b"
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) { out += static_cast<char>(std::strtol(std::string(s.substr(i + 1, 2)).c_str(), nullptr, 16)); i += 2; }
        else out += s[i];
    }
    return out;
}

} // namespace

std::string web_letter(const std::string& html, std::function<std::string(const std::string&)> to, std::function<std::string(const std::string&)> picture) {
    const xml::Tree t(html, true);
    const Node* const body = t.root().deep("body");
    Web w{.to = std::move(to), .picture = std::move(picture), .prefix = "letter-", .letter = true};
    w.blocks(body ? *body : t.root());
    return w.page.take();
}

std::string epub(const Zip& z, Pictures& pictures) {
    if (z.read("META-INF/encryption.xml").contains("aes")) throw Trouble("This book is locked: only the shop's own program opens it.");
    const xml::Tree box(z.read("META-INF/container.xml"));
    const Node* const file = box.root().deep("rootfile");
    const std::string main = file ? file->at("full-path") : "";
    const xml::Tree book(z.read(main));
    const Node* const pack = book.root().child("package");
    if (!pack) throw Trouble("This book is damaged: its list of chapters can't be found.");
    struct Item { std::string part, type, properties; };
    std::map<std::string, Item> items;
    if (const Node* m = pack->child("manifest")) for (const Node& i : *m) if (i.is("item")) items[i.at("id")] = {beside(main, unescaped(i.at("href"))), i.at("media-type"), i.at("properties")};
    std::vector<std::string> spine;
    std::map<std::string, std::string> prefix;   // of each chapter's anchors
    if (const Node* s = pack->child("spine")) for (const Node& i : *s) if (const auto it = items.find(i.at("idref")); it != items.end() && !prefix.contains(it->second.part)) { prefix[it->second.part] = "part" + std::to_string(spine.size() + 1); spine.push_back(it->second.part); }

    const auto web = [&](const std::string& part) {
        Web w;
        w.prefix = prefix.contains(part) ? prefix[part] + "-" : "";
        w.to = [&prefix, part](const std::string& href) {
            const auto hash = href.find('#');
            const std::string name = hash == 0 ? part : beside(part, unescaped(href.substr(0, hash)));
            const auto it = prefix.find(name);
            if (href.contains("://") || href.starts_with("mailto:")) return href;
            return it == prefix.end() ? std::string() : "#" + it->second + (hash == href.npos ? "" : "-" + Web::address_name(href.substr(hash + 1)));
        };
        w.picture = [&z, &pictures, part](const std::string& src) { return src.contains("://") || src.starts_with("data:") ? std::string() : pictures.keep(z.read(beside(part, unescaped(src)))); };
        return w;
    };

    Page top;
    const Node* const about = pack->child("metadata");
    std::string cover, title = about ? trimmed(about->value("title", "") + (about->child("title") ? about->child("title")->all_text() : "")) : "", by, contents;
    if (about) for (const Node& m : *about) {
        if (m.is("creator")) by += (by.empty() ? "" : ", ") + trimmed(m.all_text());
        if (m.is("meta") && m.at("name") == "cover") if (const auto it = items.find(m.at("content")); it != items.end()) cover = it->second.part;
    }
    for (const auto& [id, i] : items) {
        if (i.properties.contains("cover-image")) cover = i.part;
        if (i.properties.contains("nav")) {
            const xml::Tree t(z.read(i.part), true);
            if (const Node* n = t.root().deep("nav")) { Web w = web(i.part); for (const Node& l : *n) if (l.is("ol")) w.list(l, 0); contents = w.page.take(); }
        }
    }
    if (contents.empty()) for (const auto& [id, i] : items) {
        if (!i.type.contains("dtbncx")) continue;
        const xml::Tree t(z.read(i.part));
        Web w = web(i.part);
        const auto walk = [&](const auto& self, const Node& in, int level) -> void {
            for (const Node& p : in) {
                if (!p.is("navPoint") || level > 20) continue;
                Words one;
                Look l;
                l.link = w.to(p.value("content", "src"));
                if (const Node* n = p.child("navLabel/text")) one.add(trimmed(n->all_text()), l);
                w.page.item(level, "", one.take());
                self(self, p, level + 1);
            }
        };
        if (const Node* m = t.root().deep("navMap")) walk(walk, *m, 0);
        contents = w.page.take();
    }
    if (!title.empty()) top.heading(1, escaped(title));
    if (!by.empty()) top.paragraph("*" + escaped(by) + "*");
    const std::string front = cover.empty() ? "" : pictures.keep(z.read(cover));
    if (!front.empty()) top.picture(front, "The cover", 300);
    if (!contents.empty()) top.fold("Contents", contents);
    std::string out = top.take();
    for (const auto& part : spine) {
        const xml::Tree t(z.read(part), true);
        const Node* const body = t.root().deep("body");
        if (!body) continue;
        Web w = web(part);
        w.blocks(*body);
        const std::string md = w.page.take();
        if (md.empty()) continue;
        if (!front.empty() && out.size() < 100'000 && md.contains(front)) {   // the cover again, and nothing else
            bool tag = false;
            const bool words = std::ranges::any_of(md, [&](char c) { if (c == '<') tag = true; const bool in = tag; if (c == '>') tag = false; return !in && c != '\n' && c != ' '; });
            if (!words) continue;
        }
        out += (out.empty() ? "" : "\n---\n\n") + ("<a id=\"" + prefix[part] + "\"></a>\n\n" + md);
    }
    return out;
}

std::string fb2(std::string_view bytes, Pictures& pictures) {
    const xml::Tree t{std::string(bytes)};
    const Node* const book = t.root().child("FictionBook");
    if (!book) throw Trouble("This book is damaged: its text can't be found.");
    std::map<std::string, const Node*> data;
    for (const Node& b : *book) if (b.is("binary")) data[b.at("id")] = &b;
    Web w;
    w.to = [](const std::string& href) { return href.starts_with('#') ? "#" + Web::address_name(href.substr(1)) : href; };
    w.picture = [&](const std::string& src) { const auto it = data.find(src.starts_with('#') ? src.substr(1) : src); return it == data.end() ? std::string() : pictures.keep(base64(it->second->all_text())); };
    if (const Node* info = book->child("description/title-info")) {
        if (const Node* n = info->child("book-title")) w.page.heading(1, escaped(trimmed(n->all_text())));
        std::string by;
        for (const Node& a : *info) if (a.is("author")) { std::string who; for (const char* k : {"first-name", "middle-name", "last-name"}) if (const Node* n = a.child(k)) who += (who.empty() ? "" : " ") + trimmed(n->all_text()); if (!who.empty()) by += (by.empty() ? "" : ", ") + who; }
        if (!by.empty()) w.page.paragraph("*" + escaped(by) + "*");
        if (const Node* c = info->child("coverpage")) w.blocks(*c);
        if (const Node* a = info->child("annotation")) w.blocks(*a);
    }
    for (const Node& b : *book) if (b.is("body")) { w.page.rule(); w.blocks(b); }
    return w.page.take();
}

} // namespace eemacs::office
