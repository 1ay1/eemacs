// eemacs::office — workbooks: Excel's (.xlsx, .xlsm) and OpenDocument's (.ods),
// a sheet at a time and row by row: a sheet of a million cells is never a tree.

#include "csv.hpp"
#include "kinds.hpp"
#include "numbers.hpp"
#include "parts.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <utility>

namespace eemacs::office {

namespace {

using Kind = xml::Reader::Kind;

constexpr int kMostRows = 1'048'576, kMostColumns = 16'384;

/// The value of a tag's attribute, without a copy; for what is asked a million times.
[[nodiscard]] std::string_view quick(std::string_view attrs, std::string_view name) {
    for (std::size_t i = 0; (i = attrs.find(name, i)) != attrs.npos; i += name.size()) {
        const std::size_t q = i + name.size() + 1;
        if ((i > 0 && attrs[i - 1] != ' ' && attrs[i - 1] != '\n') || q >= attrs.size() || attrs[q - 1] != '=') continue;
        const auto e = attrs.find(attrs[q], q + 1);
        return e == attrs.npos ? std::string_view{} : attrs.substr(q + 1, e - q - 1);
    }
    return {};
}
[[nodiscard]] int whole(std::string_view s, int otherwise = 0) {
    int n = otherwise;
    std::from_chars(s.data(), s.data() + s.size(), n);
    return n;
}

struct Named { std::string name, part; };
struct Book { std::string main; std::map<std::string, Relation> links; std::vector<Named> sheets; bool from_1904 = false; };

[[nodiscard]] Book book_of(const Zip& z) {
    Book b;
    b.main = main_part(z, "xl/workbook.xml");
    b.links = relations(z, b.main);
    const std::string s = xml::utf8(z.read(b.main));
    xml::Reader r(s);
    for (auto k = r.next(); k != Kind::end; k = r.next()) {
        if (k != Kind::open) continue;
        if (r.is("workbookPr")) { const auto v = r.at("date1904"); b.from_1904 = v == "1" || v == "true"; }
        if (!r.is("sheet")) continue;
        const auto it = b.links.find(r.at("r:id").empty() ? r.at("id") : r.at("r:id"));
        if (it == b.links.end() || !it->second.type.ends_with("/worksheet")) continue;   // (a sheet that is one chart)
        std::string name = r.at("name");
        if (r.at("state").contains("idden")) name += " (hidden)";
        b.sheets.push_back({std::move(name), it->second.target});
    }
    return b;
}

[[nodiscard]] std::vector<std::string> shared_words(const std::string& s) {
    std::vector<std::string> out;
    xml::Reader r(s);
    bool in = false;
    int aside = 0;   // how it is said, in Japanese
    for (auto k = r.next(); k != Kind::end; k = r.next()) {
        if (k == Kind::text) { if (in && aside == 0 && !out.empty()) out.back() += r.verbatim ? std::string(r.text) : xml::decode(r.text); }
        else if (r.is("si")) { if (k == Kind::open) out.emplace_back(); }
        else if (r.is("t")) in = k == Kind::open;
        else if (r.is("rPh")) aside = k == Kind::open;
    }
    return out;
}

/// The format of each of the styles a cell can have.
[[nodiscard]] std::vector<std::string> formats(const std::string& s) {
    std::map<int, std::string> own;
    std::vector<std::string> out;
    xml::Reader r(s);
    bool in = false;
    for (auto k = r.next(); k != Kind::end; k = r.next()) {
        if (k == Kind::text) continue;
        if (r.is("cellXfs")) in = k == Kind::open;
        else if (k != Kind::open) continue;
        else if (r.is("numFmt")) own[whole(r.at("numFmtId"))] = r.at("formatCode");
        else if (in && r.is("xf")) {
            const int id = whole(r.at("numFmtId"));
            const auto it = own.find(id);
            out.emplace_back(it != own.end() ? std::string_view(it->second) : built_in_format(id));
        }
    }
    return out;
}

/// "BC12": 54.
[[nodiscard]] int column_of(std::string_view at) {
    int n = 0;
    for (const char c : at) { if (c < 'A' || c > 'Z' || n > kMostColumns) break; n = n * 26 + (c - 'A' + 1); }
    return n - 1;
}

[[nodiscard]] std::string excel_sheet(const Zip& z, const Book& b, const Named& which) {
    const auto words = shared_words(xml::utf8(z.read(related(b.links, "sharedStrings"))));
    const auto looks = formats(xml::utf8(z.read(related(b.links, "styles"))));
    const std::string s = xml::utf8(z.read(which.part));
    Csv out;
    xml::Reader r(s);
    int row = 0, column = -1, style = 0;
    std::string type, value;
    enum class In : char { nothing, value, words } in = In::nothing;
    for (auto k = r.next(); k != Kind::end && !out.full(); k = r.next()) {
        if (k == Kind::text) {
            if (in != In::nothing) { if (r.verbatim || !r.text.contains('&')) value += r.text; else value += xml::decode(r.text); }
            continue;
        }
        const bool open = k == Kind::open;
        if (r.is("c")) {
            if (open) {
                const auto at = quick(r.attrs, "r");
                column = at.empty() ? column + 1 : column_of(at);
                type = quick(r.attrs, "t"), style = whole(quick(r.attrs, "s"));
                value.clear();
                continue;
            }
            if (value.empty() || column < 0 || column >= kMostColumns) continue;
            const std::string_view look = style >= 0 && static_cast<std::size_t>(style) < looks.size() ? std::string_view(looks[static_cast<std::size_t>(style)]) : std::string_view();
            if (type == "s") {
                const auto n = static_cast<std::size_t>(std::max(0, whole(value, -1)));
                if (n < words.size()) { if (look.contains('@') && look != "@") out.cell(column, words_shown(words[n], look)); else out.cell(column, words[n]); }
            } else if (type == "b") out.cell(column, value == "1" ? "TRUE" : "FALSE");
            else if (type.empty() || type == "n") {
                double v = 0;
                const auto e = std::from_chars(value.data(), value.data() + value.size(), v);
                if (e.ec == std::errc()) out.cell(column, number_shown(v, look, b.from_1904)); else out.cell(column, value);
            } else out.cell(column, type == "d" && value.ends_with("T00:00:00") ? value.substr(0, 10) : value);
        } else if (r.is("v")) in = open ? In::value : In::nothing;
        else if (r.is("t")) in = open ? In::words : In::nothing;
        else if (r.is("row")) {
            if (!open) { out.row(); continue; }
            const int n = std::clamp(whole(quick(r.attrs, "r"), row + 1), 1, kMostRows);
            if (n > row + 1) out.rows(n - row - 1);
            row = std::max(n, row + 1), column = -1;
        } else if (r.is("sheetData") && !open) break;
    }
    return out.take();
}

// ── OpenDocument: every cell has the words it shows beside its value ────

[[nodiscard]] std::vector<std::string> open_names(const std::string& s) {
    std::vector<std::string> out;
    xml::Reader r(s);
    int deep = 0;
    for (auto k = r.next(); k != Kind::end; k = r.next()) {
        if (k == Kind::text || r.name != "table:table") continue;
        if (k == Kind::close) --deep;
        else if (deep++ == 0) out.push_back(r.at("table:name"));
    }
    return out;
}

[[nodiscard]] std::string open_sheet(const std::string& s, int which) {
    Csv out;
    xml::Reader r(s);
    int table = -1, deep = 0, column = 0, again = 1, row_again = 1, aside = 0, lines = 0;
    std::string value;
    std::vector<std::pair<int, std::string>> cells;   // a row that is there more than once
    for (auto k = r.next(); k != Kind::end && !out.full(); k = r.next()) {
        if (k != Kind::text && r.name == "table:table") {
            if (k == Kind::open) { if (deep++ == 0) ++table; }
            else if (--deep == 0 && table == which) break;
            continue;
        }
        if (table != which || deep != 1) continue;
        if (k == Kind::text) { if (aside == 0 && lines > 0) value += r.verbatim ? std::string(r.text) : xml::decode(r.text); continue; }
        const bool open = k == Kind::open;
        if (r.is("annotation") || r.is("shapes") || r.is("frame")) aside += open ? 1 : -1;
        else if (aside > 0) continue;
        else if (r.is("table-row")) {
            if (open) { row_again = std::clamp(whole(r.at("number-rows-repeated"), 1), 1, kMostRows); column = 0, cells.clear(); continue; }
            if (cells.empty()) { out.rows(row_again); continue; }
            for (int i = 0; i < row_again && !out.full(); ++i) { for (const auto& [c, w] : cells) out.cell(c, w); out.row(); }
        } else if (r.is("table-cell") || r.is("covered-table-cell")) {
            if (open) { again = std::clamp(whole(r.at("number-columns-repeated"), 1), 1, kMostColumns); value.clear(), lines = 0; continue; }
            if (!value.empty()) for (int i = 0; i < again && column + i < kMostColumns; ++i) cells.emplace_back(column + i, value);
            column = std::min(column + again, kMostColumns), lines = 0;
        } else if (r.is("p") && open) { if (lines++ > 0) value += '\n'; }
        else if (r.is("s") && open) value.append(static_cast<std::size_t>(std::clamp(whole(r.at("c"), 1), 1, 200)), ' ');
        else if (r.is("tab") && open) value += ' ';
        else if (r.is("line-break") && open) value += '\n';
    }
    return out.take();
}

[[nodiscard]] std::string open_text(const Zip& z) { return xml::utf8(z.read("content.xml")); }

/// What kind of workbook it is, or Trouble.
[[nodiscard]] bool excel(const Zip& z) {
    if (z.has("content.xml")) return false;
    if (z.has("xl/workbook.bin")) throw Trouble("This is a binary Excel file (.xlsb). Save it as .xlsx to see it here.");
    return true;
}

} // namespace

std::vector<std::string> sheets(const std::string& file) {
    const File f(file);
    if (old_workbook(f.all())) return old_sheets(f.all());
    const Zip z(f.all());
    if (z.entries().empty()) return other_sheets(text(f.all()));
    if (!excel(z)) return open_names(open_text(z));
    std::vector<std::string> out;
    for (auto& s : book_of(z).sheets) out.push_back(std::move(s.name));
    return out;
}

std::string sheet(const std::string& file, int n) {
    const File f(file);
    if (old_workbook(f.all())) return old_sheet(f.all(), static_cast<std::size_t>(n));
    const Zip z(f.all());
    if (z.entries().empty()) return other_sheet(text(f.all()), static_cast<std::size_t>(n));
    if (!excel(z)) return open_sheet(open_text(z), n);
    const Book b = book_of(z);
    if (b.sheets.empty()) throw Trouble("This workbook has no sheets that can be shown.");
    if (n < 0 || static_cast<std::size_t>(n) >= b.sheets.size()) throw Trouble("This workbook has no such sheet any more.");
    return excel_sheet(z, b, b.sheets[static_cast<std::size_t>(n)]);
}

} // namespace eemacs::office
