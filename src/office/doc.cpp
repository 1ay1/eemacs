// eemacs::office — Word's documents from before 2007 (.doc) as a page.

#include "doc_file.hpp"
#include "kinds.hpp"
#include "parts.hpp"
#include "xml.hpp"

#include <algorithm>
#include <map>
#include <utility>

namespace eemacs::office {

namespace {

class Doc {
  public:
    Doc(Bytes b, Pictures& pictures) : f_(b), pictures_(pictures) {
        drawings();
        foot_ = f_.places(2, 2), remarks_ = f_.places(4, 30), foot_at_ = f_.places(3, 0).at, remarks_at_ = f_.places(5, 0).at;
        if (!f_.old()) ends_ = f_.places(46, 2), ends_at_ = f_.places(47, 0).at, boxes_at_ = f_.places(56, 22).at;
        // who wrote the remarks: names, one after the other
        const Bytes names = f_.old() ? Bytes{} : f_.table(36);
        for (std::size_t at = 0; at + 2 <= names.size(); at += 2 + le16(names, at) * std::size_t{2}) who_.push_back(wide(part(names, at + 2, le16(names, at) * std::size_t{2})));
    }

    [[nodiscard]] std::string shown() {
        Page page;
        const auto [from, to] = f_.story(DocFile::kText);
        blocks(from, to, page);
        std::string out = page.take();
        if (trimmed(out).empty() && !f_.old()) {   // a sheet of writing paper: all it has is at the top and the bottom
            const auto heads = f_.story(DocFile::kHeads);
            Page in;
            blocks(heads.first, heads.second, in, heads.second);
            out = in.take();
        }
        if (trimmed(out).empty() && drawn_) out = "*This document only has drawings, which can't be shown here.*\n";
        for (std::size_t i = 0; i < notes_.size(); ++i) {   // (a note may name another)
            const auto [name, story, a, b] = notes_[i];
            Page in;
            blocks(f_.story(story).first + a, f_.story(story).first + b, in, f_.story(story).second);
            std::string t = under(in.take(), "    ");
            t.erase(0, std::min(t.find_first_not_of(' '), t.size()));
            out += "\n[^" + name + "]: " + (t.empty() ? "\u00a0\n" : t);
        }
        if (changes_) out = "> [!NOTE]\n> This document has changes nobody has accepted yet: what was added is <u>underlined</u>, what was taken out is ~~struck through~~.\n\n" + out;
        return out;
    }

  private:
    struct Field { std::string code; bool result = false; std::string was; };
    struct Line {   // what was met in a paragraph, beside its words
        Words words;
        std::vector<std::size_t> remarks;
        std::vector<std::uint32_t> boxes;
    };
    struct Row { std::vector<std::string> cells; std::vector<int> edges; };
    struct Table { std::vector<Row> rows; std::vector<std::string> cells; Page cell{true}; bool begun = false; };
    struct Note { std::string name; DocFile::Story story; std::size_t from, to; };

    // ── drawings ────────────────────────────────────────────────────────
    void drawings() {
        if (f_.old()) return;
        const Bytes all = f_.table(50);
        gallery_ = Gallery(all, f_.main());
        const auto first = within(all, 0xF000);
        for (std::size_t at = first ? 9 + first->in.size() : all.size(); at < all.size();) {   // (a byte before each)
            const auto page = within(all.subspan(at), 0xF002);
            if (!page || page->at != 0) break;
            shapes(page->in);
            at += 9 + page->in.size();
        }
        spots_ = f_.places(40, 26);
    }
    void shapes(Bytes b, int deep = 0) {
        records(b, [&](const Rec& r) {
            if (r.is == 0xF003 && deep < 20) shapes(r.in, deep + 1);
            else if (r.is == 0xF004) if (const auto id = within(r.in, 0xF00A)) shapes_.emplace(le32(id->in, 0), r.in);
        });
    }
    void drawing(std::size_t at, Line& l) {
        drawn_ = true;
        for (std::size_t i = std::ranges::lower_bound(spots_.at, at) - spots_.at.begin(); i < spots_.of.size() && spots_.at[i] == at; ++i) {
            const auto it = shapes_.find(le32(spots_.of[i], 0));
            if (it == shapes_.end()) continue;
            if (const auto n = option(it->second, 0x104)) picture(gallery_.picture(n), (le32(spots_.of[i], 12) - le32(spots_.of[i], 4)) / 15., 0, l.words);
            if (const auto n = option(it->second, 0x80) >> 16) l.boxes.push_back(n);
        }
    }
    void picture(const std::string& bytes_, double w, double h, Words& to) {
        const std::string file = pictures_.keep(bytes_);
        if (file.empty()) to.add("[A picture of a kind that can't be shown here]");
        else to.raw(picture_tag(file, "", w > 8 && w < 5000 ? w : 0, h > 8 && h < 5000 ? h : 0), link_);
    }
    void inline_picture(std::uint32_t at, Words& to) {
        const Bytes b = part(f_.data(), at, f_.data().size());
        const std::size_t head = le16(b, 4);
        if (head < 0x20 || le32(b, 0) <= head) return;
        Bytes in = part(b, head, le32(b, 0) - head);
        if (le16(b, 6) == 0x66) in = part(in, 1 + at8(in, 0), in.size());   // (its name)
        picture(picture_in(in), le16(b, 0x1C) * (le16(b, 0x20) / 1000.) / 15, le16(b, 0x1E) * (le16(b, 0x22) / 1000.) / 15, to);
    }

    // ── words ───────────────────────────────────────────────────────────
    void field(char16_t c, Words& to) {
        if (c == 0x13) { if (fields_.size() < 100) fields_.push_back({{}, false, link_}); return; }
        if (fields_.empty()) return;
        Field& f = fields_.back();
        if (c == 0x15) {
            const std::string says = f.result ? "" : said_by(trimmed(f.code));
            link_ = f.was, fields_.pop_back();
            if (!says.empty() && !in_code()) to.add(says);
            return;
        }
        f.result = true;
        const std::string code = trimmed(f.code);
        if (!lower(code.substr(0, 9)).starts_with("hyperlink")) return;
        const auto a = code.find('"'), b = a == code.npos ? a : code.find('"', a + 1);
        if (b != code.npos && !code.substr(0, a).contains("\\l")) link_ = code.substr(a + 1, b - a - 1);
    }
    /// What a field shows that keeps no result: "[Click here to type]", and how a Japanese word is read.
    [[nodiscard]] static std::string said_by(const std::string& code) {
        const std::string low = lower(code);
        if (low.starts_with("macrobutton ")) {
            const auto name = code.find_first_not_of(' ', 12), says = code.find(' ', std::min(name, code.size()));
            return says == code.npos ? "" : trimmed(code.substr(says));
        }
        if (!low.starts_with("eq ")) return {};
        const auto up = low.find("\\s\\up"), open = low.find('(', up), shut = low.find("),", open), end = low.rfind(')');
        if (up == low.npos || open == low.npos || shut == low.npos || end < shut + 2) return {};
        return code.substr(shut + 2, end - shut - 2) + " (" + code.substr(open + 1, shut - open - 1) + ")";
    }
    [[nodiscard]] bool in_code() const { return std::ranges::any_of(fields_, [](const Field& f) { return !f.result; }); }

    void words(std::size_t from, std::size_t to, const DocPara& p, bool heading, Line& l) {
        const auto& all = f_.letters();
        const DocStyle& style = f_.style(p.style);
        for (std::size_t at = from; at < to;) {
            auto [look, end] = f_.look(at, p.style);
            end = std::min(end, to);
            Look k;
            k.bold = look.bold && !heading, k.italic = look.italic, k.strike = look.strike || look.gone, k.mark = look.mark, k.lift = look.lift;
            k.code = !style.code && typewriter(f_.font(look.font));
            std::string plain;
            const auto flush = [&] {
                k.link = link_, k.under = (look.under && link_.empty()) || look.fresh;
                if (look.caps) for (char& c : plain) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
                if (!plain.empty()) l.words.add(std::exchange(plain, {}), k), changes_ = changes_ || look.gone || look.fresh;
            };
            for (; at < end; ++at) {
                char32_t c = all[at];
                if (c >= 0x13 && c <= 0x15) { flush(); field(static_cast<char16_t>(c), l.words); continue; }
                if (c >= 0xD800 && c < 0xDC00 && at + 1 < all.size() && all[at + 1] >= 0xDC00 && all[at + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (all[++at] - 0xDC00u);
                if (in_code()) { if (c >= ' ') xml::put(fields_.back().code, c); continue; }
                if (look.hidden) continue;
                if (look.special && look.sign && c == 0x28) plain += symbol(look.sign >> 16, f_.font(look.sign & 0xFFFF));
                else if (c == 0x01 || c == 0x02 || c == 0x05 || c == 0x08) { flush(); if (look.special) special(static_cast<int>(c), at, look, l); }
                else if (c == 0x0B) plain += '\n';
                else if (c == 0x0E) plain += ' ';
                else if (c == 0x1E) plain += "\u2011";
                else if (c == 0x1F) plain += "\u00AD";
                else if (c >= 0xF000 && c < 0xF100) plain += symbol(c, f_.font(look.font));
                else if (c == '\t' || c >= ' ') xml::put(plain, c);
            }
            flush();
        }
    }
    void special(int c, std::size_t at, const DocLook& look, Line& l) {
        if (c == 0x01) { if (look.picture != ~0u && !look.object) inline_picture(look.picture, l.words); return; }
        if (c == 0x08) { drawing(at, l); return; }
        const auto which = [&](const DocFile::Places& p) { const auto it = std::ranges::lower_bound(p.at, at); return it != p.at.end() && *it == at ? static_cast<std::size_t>(it - p.at.begin()) : p.of.size(); };
        if (c == 0x05) { if (const auto n = which(remarks_); n < remarks_.of.size()) l.remarks.push_back(n); return; }
        if (const auto n = which(foot_); n < foot_.of.size()) note("f" + std::to_string(n + 1), DocFile::kFoot, foot_at_, n, l);
        else if (const auto m = which(ends_); m < ends_.of.size()) note("e" + std::to_string(m + 1), DocFile::kEnds, ends_at_, m, l);
    }
    void note(const std::string& name, DocFile::Story story, const std::vector<std::uint32_t>& at, std::size_t n, Line& l) {
        l.words.raw("[^" + name + "]");
        if (n + 1 < at.size() && std::ranges::find(notes_, name, &Note::name) == notes_.end()) notes_.push_back({name, story, at[n], at[n + 1]});
    }

    // ── paragraphs ──────────────────────────────────────────────────────
    void blocks(std::size_t from, std::size_t to, Page& page, std::size_t most = ~std::size_t{0}) {
        const auto& all = f_.letters();
        to = std::min({to, most, all.size()});
        if (++deep_ > 6) { --deep_; return; }
        const auto fields = std::exchange(fields_, {});
        const auto link = std::exchange(link_, {});
        Table table;
        for (std::size_t at = from; at < to;) {
            std::size_t end = std::min(all.find_first_of(u"\r\x07\x0C", at), to);
            const char16_t with = end < to ? all[end] : u'\r';
            const DocPara p = f_.para(std::min(end, to - 1));
            const bool in_table = p.in_table && (with == 7 || with == '\r');
            if (!in_table && table.begun) finish(table, page);
            if (in_table && p.row_ends && with == 7) end_row(table, p);
            else {
                paragraph(at, end, p, in_table ? table.cell : page);
                if (in_table) table.begun = true;
                if (in_table && with == 7) end_listing(table.cell), table.cells.push_back(std::exchange(table.cell, Page(true)).take());
            }
            if (with == 0x0C && f_.page_ends(end)) end_listing(page), page.rule();
            at = end + 1;
        }
        if (table.begun) finish(table, page);
        end_listing(page);
        fields_ = fields, link_ = link, --deep_;
    }
    void end_listing(Page& page) { if (!listing_.empty()) page.code(std::exchange(listing_, {})); }

    void paragraph(std::size_t from, std::size_t to, const DocPara& p, Page& page) {
        const DocStyle& s = f_.style(p.style);
        int heading = s.title ? 1 : p.outline >= 0 && p.outline < 9 ? p.outline + 1 : p.outline == 9 ? 0 : s.heading;
        heading = std::min(heading, 6);
        if (page.cell()) heading = 0;
        Line l;
        words(from, to, p, heading > 0, l);
        if (s.contents) return;   // the pages are elsewhere here, and the outline has the headings
        if (p.new_page && !page.cell()) end_listing(page), page.rule();
        const bool words = !l.words.empty();
        const bool code = s.code || (!heading && !p.list && l.words.all_code());
        if (code && !page.cell()) { if (words || !listing_.empty()) (listing_ += l.words.plain()) += '\n'; }
        else {
            end_listing(page);
            const auto label = words ? list_label(p) : std::nullopt;
            const std::string md = l.words.take();
            if (!words) { if (!trimmed(md).empty() && md.find_first_not_of("\u2003 ") != md.npos) page.paragraph(md, p.side ? p.side : 'l'); }
            else if (heading) page.heading(heading, label && !label->empty() ? escaped(*label) + " " + md : md);
            else if (label) page.item(std::clamp(f_.old() ? 0 : p.level, 0, 8), *label, md);
            else page.paragraph(md, p.side, s.quote ? 1 : 0);
        }
        for (const auto n : l.boxes) if (n < boxes_at_.size()) { Page in; const auto a = f_.story(DocFile::kBoxes); blocks(a.first + boxes_at_[n - 1], a.first + boxes_at_[n], in, a.second); if (!in.empty()) page.block(under(in.take(), "> ")); }
        for (const auto n : l.remarks) remark(n, page);
    }
    [[nodiscard]] std::optional<std::string> list_label(const DocPara& p) {
        if (!f_.old()) return p.list > 0 && p.list < 2047 ? f_.lists.next(std::to_string(p.list), std::clamp(p.level, 0, 8)) : std::nullopt;
        // (Word 6 only says that it is numbered, or has a bullet)
        if (p.level == 11) return "";
        if (p.level != 10) { count_ = 0; return std::nullopt; }
        return std::to_string(++count_) + ".";
    }
    void remark(std::size_t n, Page& page) {
        if (n + 1 >= remarks_at_.size()) return;
        Page in;
        const auto a = f_.story(DocFile::kRemarks);
        blocks(a.first + remarks_at_[n], a.first + remarks_at_[n + 1], in, a.second);
        const std::size_t who = le16(remarks_.of[n], 20);
        page.block("> [!NOTE]\n> **" + escaped(who < who_.size() && !who_[who].empty() ? who_[who] : "Comment") + "**\n>\n" + under(in.take(), "> "));
    }

    // ── tables ──────────────────────────────────────────────────────────
    static void end_row(Table& t, const DocPara& p) {
        Row r{std::exchange(t.cells, {}), {}};
        const std::size_t n = at8(p.columns, 0);
        for (std::size_t i = 0; i <= n && n > 0; ++i) r.edges.push_back(static_cast<std::int16_t>(le16(p.columns, 1 + i * 2)));
        if (r.edges.size() != r.cells.size() + 1 || !std::ranges::is_sorted(r.edges)) r.edges.clear();
        t.rows.push_back(std::move(r)), t.begun = true;
    }
    void finish(Table& t, Page& page) {
        if (!t.cell.empty()) end_listing(t.cell), t.cells.push_back(t.cell.take());
        if (!t.cells.empty()) t.rows.push_back({std::move(t.cells), {}});
        // rows may have cells of different widths: a column begins wherever a cell does
        std::vector<int> begins;
        for (const Row& r : t.rows) for (std::size_t i = 0; i + 1 < r.edges.size(); ++i) begins.push_back(r.edges[i]);
        std::ranges::sort(begins);
        begins.erase(std::ranges::unique(begins, [](int a, int b) { return b - a < 120; }).begin(), begins.end());
        Rows rows;
        for (Row& r : t.rows) {
            auto& to = rows.emplace_back();
            for (std::size_t i = 0; i < r.cells.size(); ++i) {
                std::size_t column = to.size();
                if (!r.edges.empty() && begins.size() < 64) column = std::max(column, static_cast<std::size_t>(std::ranges::upper_bound(begins, r.edges[i]) - begins.begin()) - 1);
                to.resize(column), to.push_back(std::move(r.cells[i]));
            }
        }
        t = Table{};
        if (rows.size() == 1 && rows[0].size() == 1) { if (!rows[0][0].empty()) page.block("> " + rows[0][0]); return; }   // one cell: a frame around words
        page.table(std::move(rows));
    }

    DocFile   f_;
    Pictures& pictures_;
    Gallery   gallery_;
    std::map<std::uint32_t, Bytes> shapes_;
    DocFile::Places spots_, foot_, ends_, remarks_;
    std::vector<std::uint32_t> foot_at_, ends_at_, remarks_at_, boxes_at_;
    std::vector<std::string> who_;
    std::vector<Note>  notes_;
    std::vector<Field> fields_;
    std::string link_, listing_;
    bool        changes_ = false, drawn_ = false;
    int         deep_ = 0, count_ = 0;
};

} // namespace

std::string doc(Bytes b, Pictures& pictures) { return Doc(b, pictures).shown(); }

} // namespace eemacs::office
