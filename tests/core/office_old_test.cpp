// eemacs::office — Office's files from before 2007.

#include <eemacs/office/office.hpp>

#include "office_test.hpp"

#include <bit>
#include <cstdio>
#include <string>

using namespace office_test;
using namespace std::string_literals;

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* what, int line) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    std::printf("line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

const Folder g_folder;

// ── workbooks ───────────────────────────────────────────────────────────

std::string record(std::uint32_t is, const std::string& in) { return low(is, 2) + low(static_cast<std::uint32_t>(in.size()), 2) + in; }
std::string at(int row, int column, int look = 0) { return low(static_cast<std::uint32_t>(row), 2) + low(static_cast<std::uint32_t>(column), 2) + low(static_cast<std::uint32_t>(look), 2); }
std::string real(double v) { const auto n = std::bit_cast<std::uint64_t>(v); return low(static_cast<std::uint32_t>(n), 4) + low(static_cast<std::uint32_t>(n >> 32), 4); }

std::string shown(const std::string& bytes, int n = 0) {
    try { return eemacs::office::sheet(g_folder.file("a.xls", bytes), n); }
    catch (const eemacs::office::Trouble& e) { return "trouble: "s + e.what(); }
}

/// Excel 97: two sheets, the second hidden.
std::string stream(const std::string& cells, const std::string& about = "") {
    const std::string begin = record(0x809, low(0x600, 2) + low(5, 2) + low(0, 4)), end = record(0x0A, "");
    const std::string words = record(0xFC, low(4, 4) + low(4, 4) + low(5, 2) + "\0plain"s + low(4, 2) + "\1"s + wide("wi")) + record(0x3C, "\0de"s + low(2, 2) + "\x0C"s + low(1, 2) + low(3, 4) + "ab" + low(0, 4) + "xyz" + low(4, 2) + "\0a,\"b"s);
    const std::string looks = record(0x41E, low(164, 2) + low(7, 2) + "\0" "0.0\" k\""s) + record(0xE0, low(0, 4)) + record(0xE0, low(0, 2) + low(14, 2)) + record(0xE0, low(0, 2) + low(164, 2));
    const auto sheet = [](std::size_t where, int hidden, const std::string& name) { return record(0x85, low(static_cast<std::uint32_t>(where), 4) + static_cast<char>(hidden) + "\0"s + static_cast<char>(name.size()) + "\0"s + name); };
    const std::size_t globals = begin.size() + about.size() + words.size() + looks.size() + sheet(0, 0, "One").size() + sheet(0, 1, "Two").size() + end.size();
    const std::string one = begin + cells + end;
    return begin + about + words + looks + sheet(globals, 0, "One") + sheet(globals + one.size(), 1, "Two") + end + one + begin + record(0x203, at(0, 0) + real(7)) + end;
}
std::string book(const std::string& cells, const std::string& about = "") { return ole({{"Other", std::string(5000, 'x')}, {"Workbook", stream(cells, about)}}); }

void workbooks() {
    CHECK((eemacs::office::sheets(g_folder.file("a.xls", book(""))) == std::vector<std::string>{"One", "Two (hidden)"}));
    CHECK(shown(book(""), 1) == "7\n" && shown(book("")).empty() && shown(book(""), 2).starts_with("trouble: "));
    CHECK(shown(book(record(0xFD, at(0, 0) + low(0, 4)) + record(0xFD, at(0, 1) + low(1, 4)) + record(0xFD, at(0, 2) + low(2, 4)) + record(0xFD, at(0, 4) + low(3, 4)))) == "plain,wide,ab,,\"a,\"\"b\"\n");
    // small numbers: whole, a hundredth, the top half of one
    CHECK(shown(book(record(0x27E, at(1, 0) + low(5u << 2 | 2, 4)) + record(0xBD, low(3, 2) + low(1, 2) + low(0, 2) + low(1234u << 2 | 3, 4) + low(2, 2) + low(0x40040000, 4) + low(2, 2)))) == "5\n\"\"\n,12.34,2.5 k\n");
    CHECK(shown(book(record(0x203, at(0, 0, 1) + real(45352)))) == "2024-03-01\n");
    CHECK(shown(book(record(0x203, at(0, 0, 1) + real(0)), record(0x22, low(1, 2)))) == "1904-01-01\n");
    CHECK(shown(book(record(0x205, at(0, 0) + "\1\0"s) + record(0x205, at(0, 1) + "\x07\1"s))) == "TRUE,#DIV/0!\n");
    // what a formula came to: a number; words, that come after it; yes or no
    CHECK(shown(book(record(0x06, at(0, 0) + real(1.5)) + record(0x06, at(0, 1) + "\0\0\0\0\0\0\xFF\xFF"s) + record(0x207, low(3, 2) + "\0sum"s) + record(0x06, at(0, 2) + "\1\0\0\0\0\0\xFF\xFF"s))) == "1.5,sum,FALSE\n");
    // a chart in the sheet, and rows that aren't in their order
    CHECK(shown(book(record(0x809, low(0x600, 2) + low(0x20, 2)) + record(0x203, at(0, 0) + real(9)) + record(0x0A, "") + record(0x203, at(1, 0) + real(2)) + record(0x203, at(0, 0) + real(1)))) == "1\n2\n");
    CHECK(shown(book("", record(0x2F, low(0, 6)))) == "trouble: This workbook is locked with a password.");
    CHECK(shown(ole({{"EncryptedPackage", "x"}})) == "trouble: This workbook is locked with a password.");
    // Excel 4, without a container, in the letters of Russia
    CHECK(shown(record(0x409, low(0, 2) + low(0x10, 2)) + record(0x42, low(1251, 2)) + record(0x204, at(0, 0) + low(2, 2) + "\xC4\xE0") + record(0x0A, "")) == "Да\n");
}

/// Other things that are called .xls.
void workbooks_in_name() {
    CHECK(shown("<html><table><tr><th>A</th><th colspan=\"2\">B</th></tr><tr><td>x &amp;\n y</td><td>1</td><td>2</td></tr></table></html>") == "A,B\nx & y,1,2\n");
    CHECK(shown("a\tb\r\n1\t\"x\ty\"\r\n") == "a,b\n1,x\ty\n");
    const std::string s = "<?xml version=\"1.0\"?><Workbook xmlns=\"urn:schemas-microsoft-com:office:spreadsheet\"><Styles><Style ss:ID=\"p\"><NumberFormat ss:Format=\"Percent\"/></Style></Styles><Worksheet ss:Name=\"First\"><Table><Row ss:Index=\"2\"><Cell ss:Index=\"2\" ss:StyleID=\"p\"><Data ss:Type=\"Number\">0.5</Data></Cell>"
                          "<Cell><Data ss:Type=\"DateTime\">2004-05-06T00:00:00.000</Data></Cell></Row></Table></Worksheet><Worksheet ss:Name=\"Last\"/></Workbook>";
    CHECK(shown(s) == ",50.00%,2004-05-06\n" && shown(s, 1).empty() && eemacs::office::sheets(g_folder.file("b.xls", s)).size() == 2);
}

void broken() {
    CHECK(shown("words").starts_with("trouble: ") && shown("\xD0\xCF\x11\xE0 old").starts_with("trouble: "));
    const std::string whole = book(record(0xFD, at(0, 0) + low(1, 4)) + record(0x203, at(65535, 255) + real(1)));
    CHECK(shown(whole).ends_with(",1\n"));
    for (std::size_t n = 0; n < whole.size(); n += 37) CHECK(shown(whole.substr(0, n)).size() < 400'000);
    // every number of the container pointing somewhere else, itself among them
    for (std::size_t i = 28; i < 1100; i += 2) { std::string s = whole; s[i] = '\1', s[i + 1] = '\0'; CHECK(shown(s).size() < 400'000); }
}

// ── Word and PowerPoint ─────────────────────────────────────────────────

std::string page(const std::string& name, const std::string& bytes) {
    try { return eemacs::office::document(g_folder.file(name, bytes), g_folder.at.string()); }
    catch (const eemacs::office::Trouble& e) { return "trouble: "s + e.what(); }
}

/// Word 97: letters in two pieces, one of a byte each and one of two; `heads` come after the text.
std::string word(const std::string& narrow, const std::string& two, const std::string& heads = "", std::uint32_t flags = 0x200) {
    std::string main(0x600, '\0');
    const auto put = [&](std::size_t at_, const std::string& s) { main.replace(at_, s.size(), s); };
    const auto n = static_cast<std::uint32_t>(narrow.size()), m = static_cast<std::uint32_t>(two.size()), k = static_cast<std::uint32_t>(heads.size());
    put(0, low(0xA5EC, 2) + low(193, 2)), put(10, low(flags, 2)), put(0x4C, low(n + m, 4)), put(0x54, low(k, 4));
    const std::string pieces = low(0, 4) + low(n, 4) + low(n + m + k, 4) + low(0, 2) + low(0x600 * 2 | 0x40000000, 4) + low(0, 2) + low(0, 2) + low(0x600 + n, 4) + low(0, 2);
    const std::string table = "\2"s + low(static_cast<std::uint32_t>(pieces.size()), 4) + pieces;
    put(0x9A + 33 * 8, low(0, 4) + low(static_cast<std::uint32_t>(table.size()), 4));
    return ole({{"1Table", table}, {"WordDocument", main + narrow + wide(two + heads)}});
}
void documents() {
    CHECK(page("a.doc", word("One * two\r", "three\r")) == "One \\* two\n\nthree\n");
    CHECK(page("a.doc", word("See \x13 HYPERLINK \"https://a.example/\" \x14here\x15\r", "x\r")).starts_with("See [here](https://a.example/)\n"));
    CHECK(page("a.doc", word("\x13MACROBUTTON None [Type here]\x15\r", "x\r")).starts_with("\\[Type here\\]\n"));
    CHECK(page("a.doc", word("\r", "\r", "At the top\r")).contains("At the top"));   // writing paper
    CHECK(page("a.doc", word("x\r", "y\r", "", 0x300)) == "trouble: This document is locked with a password.");
    CHECK(page("a.doc", "<html><body><h1>T</h1><p>words</p></body></html>").contains("words"));
    const std::string whole = word("One\r", "two\r");
    for (std::size_t i = 0; i < whole.size(); i += 41) CHECK(page("cut.doc", whole.substr(0, i)).size() < 100'000);
}

std::string rec(std::uint32_t is, const std::string& in, std::uint32_t kind = 0, bool holds = false) { return low(kind << 4 | (holds ? 15u : 0u), 2) + low(is, 2) + low(static_cast<std::uint32_t>(in.size()), 4) + in; }
void slides() {
    // the document, a slide, where the two are, and the last time it was saved
    const std::string said = rec(1011, low(2, 4) + low(0, 8) + low(256, 4) + low(0, 4)) + rec(3999, low(0, 4)) + rec(4008, "The plan") + rec(3999, low(1, 4)) + rec(4000, wide("First\rSecond"));
    const std::string all = rec(1000, rec(4080, said, 0, true), 0, true), slide = rec(1006, rec(1007, std::string(24, '\0')), 0, true);
    const auto there = static_cast<std::uint32_t>(all.size() + slide.size());
    const std::string places = rec(6002, low(1 | 2u << 20, 4) + low(0, 4) + low(static_cast<std::uint32_t>(all.size()), 4));
    const std::string edit = rec(4085, low(256, 4) + low(0, 4) + low(0, 4) + low(there, 4) + low(1, 4) + low(2, 4) + low(0, 4));
    const std::string body = all + slide + places + edit, user = low(0, 8) + low(20, 4) + low(0xE391C05F, 4) + low(there + static_cast<std::uint32_t>(places.size()), 4);
    const std::string whole = ole({{"PowerPoint Document", body}, {"Current User", user}});
    const std::string shown_ = page("a.ppt", whole);
    CHECK(shown_.starts_with("# The plan\n") && shown_.contains("- First\n- Second\n"));
    CHECK(page("a.ppt", ole({{"PowerPoint Document", body}, {"Current User", low(0, 12) + low(0xF3D1C4DF, 4) + low(0, 4)}})) == "trouble: This presentation is locked with a password.");
    CHECK(page("a.ppt", ole({{"PowerPoint Document", "old"}, {"Text_Content", "Only words\r"}})).contains("Only words"));
    for (std::size_t i = 0; i < whole.size(); i += 41) CHECK(page("cut.ppt", whole.substr(0, i)).size() < 100'000);
}

} // namespace

int main() {
    workbooks();
    workbooks_in_name();
    documents();
    slides();
    broken();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
