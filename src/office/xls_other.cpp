// eemacs::office — what is called .xls and is something else: many programs write
// a web page, Excel's XML of 2003 or lines with tabs, and Excel opens them all.

#include "csv.hpp"
#include "kinds.hpp"
#include "numbers.hpp"
#include "xml.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <map>

namespace eemacs::office {

namespace {

constexpr int kMostColumns = 16'384, kMostRows = 1'048'576;

[[nodiscard]] int whole(const std::string& s, int least, int most) { return std::clamp(std::atoi(s.c_str()), least, most); }

[[nodiscard]] std::string one_line(std::string_view s) {
    std::string out;
    for (const char c : s) if (static_cast<unsigned char>(c) > ' ') out += c; else if (!out.empty() && out.back() != ' ') out += ' ';
    return trimmed(out);
}

/// The rows of every table in a page, one under the other.
void web_rows(const xml::Node& n, Csv& out) {
    for (const auto& c : n) {
        if (!c.is("tr")) { web_rows(c, out); continue; }
        int column = 0;
        for (const auto& cell : c) {
            if (!cell.is("td") && !cell.is("th")) continue;
            if (column < kMostColumns) out.cell(column, one_line(cell.all_text()));
            column += whole(cell.at("colspan"), 1, kMostColumns);
        }
        out.row();
    }
}

/// <Workbook><Worksheet Name=""><Table><Row><Cell><Data Type="">: by Excel 2003.
class Xml2003 {
  public:
    explicit Xml2003(std::string s) : tree_(std::move(s)) {
        const xml::Node* const book = tree_.root().child("Workbook");
        if (!book) return;
        for (const auto& c : *book) if (c.is("Worksheet")) sheets.push_back(&c);
        if (const auto* const styles = book->child("Styles")) for (const auto& s2 : *styles) looks_[s2.at("ID")] = s2.value("NumberFormat", "Format");
    }
    [[nodiscard]] std::string shown(const xml::Node& sheet) const {
        Csv out;
        const xml::Node* const table = sheet.child("Table");
        int at = 0;
        if (table) for (const auto& r : *table) {
            if (!r.is("Row") || out.full()) continue;
            if (const int n = whole(r.at("Index"), 0, kMostRows) - 1; n > at) out.rows(n - at), at = n;
            int column = 0;
            for (const auto& c : r) {
                if (!c.is("Cell")) continue;
                if (const int n = whole(c.at("Index"), 0, kMostColumns) - 1; n > column) column = n;
                if (const auto* const d = c.child("Data"); d && column < kMostColumns) out.cell(column, value(*d, c.has("StyleID") ? c.at("StyleID") : r.at("StyleID")));
                column += 1 + whole(c.at("MergeAcross"), 0, kMostColumns);
            }
            out.row(), ++at;
        }
        return out.take();
    }
    std::vector<const xml::Node*> sheets;

  private:
    [[nodiscard]] std::string value(const xml::Node& d, const std::string& style) const {
        std::string s = d.all_text();
        const std::string type = d.at("Type");
        if (type == "Boolean") return s == "1" ? "TRUE" : "FALSE";
        if (type == "DateTime") {   // 2004-05-06T00:00:00.000
            if (s.ends_with(".000")) s.resize(s.size() - 4);
            if (s.ends_with("T00:00:00")) s.resize(s.size() - 9);
            if (const auto t = s.find('T'); t != s.npos) s[t] = ' ';
            return s;
        }
        if (type != "Number") return s;
        double v = 0;
        if (std::from_chars(s.data(), s.data() + s.size(), v).ec != std::errc()) return s;
        const auto it = looks_.find(style);
        const std::string look = it == looks_.end() ? "" : it->second;
        static const std::map<std::string, std::string, std::less<>> named{{"Fixed", "0.00"}, {"Standard", "#,##0.00"}, {"Currency", "#,##0.00"}, {"Percent", "0.00%"}, {"Scientific", "0.00E+00"}, {"General Number", ""}};
        const auto name = named.find(look);
        return number_shown(v, name == named.end() ? look : name->second);
    }
    xml::Tree                          tree_;
    std::map<std::string, std::string> looks_;
};

[[nodiscard]] bool has_any(std::string_view head, std::initializer_list<std::string_view> tags) { return std::ranges::any_of(tags, [&](std::string_view t) { return head.contains(t); }); }

enum class Is : char { nothing, web, xml, tabs };
[[nodiscard]] Is what(std::string_view s) {
    if (s.contains('\0')) return Is::nothing;
    const std::string head = lower(s.substr(0, 65536));
    if (trimmed(head).starts_with('<')) return head.contains("office:spreadsheet") ? Is::xml : has_any(head, {"<table", "<html"}) ? Is::web : Is::nothing;
    return head.contains('\t') ? Is::tabs : head.find_first_of(",;") != head.npos ? Is::tabs : Is::nothing;
}

[[nodiscard]] std::string tabs(const std::string& s) {
    if (!s.contains('\t')) return s;   // (commas: what a table is written as anyway)
    Csv out;
    for (std::size_t at = 0; at < s.size() && !out.full();) {
        int column = 0;
        for (bool row = true; row;) {
            std::string cell;
            if (at < s.size() && s[at] == '"') {
                for (++at; at < s.size(); ++at) { if (s[at] == '"') { if (at + 1 < s.size() && s[at + 1] == '"') ++at; else break; } cell += s[at]; }
                if (at < s.size()) ++at;
            }
            const auto end = std::min(s.find_first_of("\t\n", at), s.size());
            cell += s.substr(at, end - at);
            if (cell.ends_with('\r')) cell.pop_back();
            if (column < kMostColumns) out.cell(column++, cell);
            row = end < s.size() && s[end] == '\t', at = end + 1;
        }
        out.row();
    }
    return out.take();
}

} // namespace

std::vector<std::string> other_sheets(std::string_view file) {
    const std::string s = xml::utf8(std::string(file));
    const Is is = what(s);
    if (is == Is::nothing) throw Trouble("This file is damaged, or it isn't a workbook.");
    if (is != Is::xml) return {"Sheet1"};
    std::vector<std::string> out;
    const Xml2003 book(s);
    for (const auto* const n : book.sheets) out.push_back(n->at("Name"));
    return out;
}

std::string other_sheet(std::string_view file, std::size_t n) {
    const std::string s = xml::utf8(std::string(file));
    switch (what(s)) {
    case Is::nothing: break;
    case Is::tabs: return tabs(s);
    case Is::web: { const xml::Tree t(s, true); Csv out; web_rows(t.root(), out); return out.take(); }
    case Is::xml:
        const Xml2003 book(s);
        if (n >= book.sheets.size()) throw Trouble("This workbook has no such sheet any more.");
        return book.shown(*book.sheets[n]);
    }
    throw Trouble("This file is damaged, or it isn't a workbook.");
}

} // namespace eemacs::office
