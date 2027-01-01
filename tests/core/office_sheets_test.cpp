// eemacs::office — workbooks as comma separated text, and numbers as Excel shows them.

#include <eemacs/office/office.hpp>

#include "../../src/office/numbers.hpp"
#include "office_test.hpp"

#include <cstdio>
#include <string>

using namespace office_test;
using eemacs::office::number_shown;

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

std::string shown(const std::string& bytes, int n = 0) {
    try { return eemacs::office::sheet(g_folder.file("a.xlsx", bytes), n); }
    catch (const eemacs::office::Trouble& e) { return std::string("trouble: ") + e.what(); }
}

std::string book(const std::string& rows, const std::string& more = "") {
    const std::string rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";
    return zip({{"_rels/.rels", "<Relationships><Relationship Id=\"r\" Type=\"" + rel + "officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>"},
                {"xl/workbook.xml", "<workbook>" + more + "<sheets><sheet name=\"One\" r:id=\"a\"/><sheet name=\"Two &amp; more\" state=\"hidden\" r:id=\"b\"/></sheets></workbook>"},
                {"xl/_rels/workbook.xml.rels", "<Relationships><Relationship Id=\"a\" Type=\"" + rel + "worksheet\" Target=\"worksheets/sheet1.xml\"/><Relationship Id=\"b\" Type=\"" + rel + "worksheet\" Target=\"/xl/worksheets/sheet2.xml\"/>"
                 "<Relationship Id=\"s\" Type=\"" + rel + "styles\" Target=\"styles.xml\"/><Relationship Id=\"w\" Type=\"" + rel + "sharedStrings\" Target=\"sharedStrings.xml\"/></Relationships>"},
                {"xl/sharedStrings.xml", "<sst><si><t>plain</t></si><si><r><t>two </t></r><r><t>looks</t></r><rPh><t>aside</t></rPh></si><si><t>a, \"b\"</t></si></sst>"},
                {"xl/styles.xml", "<styleSheet><numFmts><numFmt numFmtId=\"164\" formatCode=\"0.0&quot; kg&quot;\"/></numFmts><cellStyleXfs><xf numFmtId=\"9\"/></cellStyleXfs><cellXfs><xf numFmtId=\"0\"/><xf numFmtId=\"14\"/><xf numFmtId=\"164\"/></cellXfs></styleSheet>"},
                {"xl/worksheets/sheet1.xml", "<worksheet><sheetData>" + rows + "</sheetData></worksheet>"},
                {"xl/worksheets/sheet2.xml", "<worksheet><sheetData><row><c><v>7</v></c></row></sheetData></worksheet>"}});
}

void numbers() {
    CHECK(number_shown(0.1 + 0.2, "") == "0.3");
    CHECK(number_shown(1234567.891, "General") == "1234567.891");
    CHECK(number_shown(1e20, "") == "1E+20");
    CHECK(number_shown(1234.5, "#,##0.00") == "1,234.50");
    CHECK(number_shown(-1234.5, "#,##0.00;(#,##0.00)") == "(1,234.50)");
    CHECK(number_shown(-3, "0.0") == "-3.0" && number_shown(-0.001, "0.00") == "0.00");
    CHECK(number_shown(0.1234, "0.00%") == "12.34%");
    CHECK(number_shown(1.005, "0.00") == "1.01");
    CHECK(number_shown(7, "000") == "007" && number_shown(0.5, "#.##") == ".5");
    CHECK(number_shown(1234567, "#,##0,\"k\"") == "1,235k");
    CHECK(number_shown(12345, "0.00E+00") == "1.23E+04");
    CHECK(number_shown(1.5, "# ?/?") == "1 1/2");
    CHECK(number_shown(5551234, "000-0000") == "555-1234");
    CHECK(number_shown(12.5, "[$\u20AC-407] #,##0.00") == "\u20AC 12.50");
    CHECK(number_shown(0, "0;-0;\"none\"") == "none");
    CHECK(number_shown(5, "[>3]\"many\";\"few\"") == "many" && number_shown(2, "[>3]\"many\";\"few\"") == "few");
    CHECK(number_shown(45352, "yyyy-mm-dd") == "2024-03-01");
    CHECK(number_shown(45352, "dddd, d mmmm yy") == "Friday, 1 March 24");
    CHECK(number_shown(59, "yyyy-mm-dd") == "1900-02-28" && number_shown(60, "yyyy-mm-dd") == "1900-02-29" && number_shown(61, "yyyy-mm-dd") == "1900-03-01");
    CHECK(number_shown(0, "yyyy-mm-dd", true) == "1904-01-01");
    CHECK(number_shown(0.75, "h:mm AM/PM") == "6:00 PM" && number_shown(0.5 + 61.0 / 86400, "hh:mm:ss") == "12:01:01");
    CHECK(number_shown(1.5, "[h]:mm") == "36:00" && number_shown(61.5 / 86400, "mm:ss.0") == "01:01.5");
}

void excel() {
    CHECK(shown(book("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"B1\" t=\"s\"><v>1</v></c><c r=\"D1\" t=\"s\"><v>2</v></c></row>")) == "plain,two looks,,\"a, \"\"b\"\"\"\n");
    CHECK(shown(book("<row><c s=\"1\"><v>45352</v></c><c s=\"2\"><f>1+1</f><v>2</v></c><c t=\"b\"><v>1</v></c><c t=\"str\"><v>x&lt;y</v></c><c t=\"inlineStr\"><is><t>in</t></is></c></row>")) == "2024-03-01,2.0 kg,TRUE,x<y,in\n");
    CHECK(shown(book("<row r=\"3\"><c r=\"A3\"><v>1</v></c></row><row r=\"5\"><c r=\"A5\"><v>2</v></c></row><row r=\"900000\"/>")) == "1\n\"\"\n2\n");
    CHECK(shown(book(""), 1) == "7\n" && shown(book(""), 0).empty() && shown(book(""), 5).starts_with("trouble: "));
    CHECK(shown(book("<row><c s=\"1\"><v>0</v></c></row>", "<workbookPr date1904=\"1\"/>")) == "1904-01-01\n");
    CHECK((eemacs::office::sheets(g_folder.file("n.xlsx", book(""))) == std::vector<std::string>{"One", "Two & more (hidden)"}));
}

void open_document() {
    const std::string o = zip({{"mimetype", "application/vnd.oasis.opendocument.spreadsheet"},
        {"content.xml", "<office:document-content><office:body><office:spreadsheet><table:table table:name=\"A\"><table:table-row table:number-rows-repeated=\"2\"><table:table-cell table:number-columns-repeated=\"2\"><text:p>x</text:p></table:table-cell>"
         "<table:covered-table-cell/><table:table-cell><office:annotation><text:p>hush</text:p></office:annotation><text:p>1<text:s/>2</text:p><text:p>3</text:p></table:table-cell></table:table-row>"
         "<table:table-row table:number-rows-repeated=\"1048000\"><table:table-cell table:number-columns-repeated=\"16384\"/></table:table-row></table:table>"
         "<table:table table:name=\"B\"><table:table-row><table:table-cell><text:p>&amp;</text:p></table:table-cell></table:table-row></table:table></office:spreadsheet></office:body></office:document-content>"}});
    CHECK(shown(o) == "x,x,,\"1 2\n3\"\nx,x,,\"1 2\n3\"\n");
    CHECK(shown(o, 1) == "&\n");
}

void broken() {
    CHECK(shown("words").starts_with("trouble: ") && shown("\xD0\xCF\x11\xE0 old").starts_with("trouble: "));
    CHECK(shown(book("<row r=\"-5\"><c r=\"ZZZZZZZZZZZZ1\"><v>1</v></c><c r=\"A1\" t=\"s\"><v>99999999999</v></c><c r=\"B1\" s=\"-3\"><v>1e999</v></c></row><row><c><v>2")).size() < 100);
    CHECK(shown(book("<row r=\"999999999\"><c r=\"XFD1\"><v>1</v></c></row>")).size() < 20000);
    const std::string whole = book("<row><c t=\"s\"><v>0</v></c></row>");
    for (std::size_t n = 0; n < whole.size(); n += 11) CHECK(shown(whole.substr(0, n)).size() < 100000);
    for (const char* f : {"[", "\"", "\\", "[$", "0.E+", "/", "?/", "[h", ";;;", "0,,,,,,", "%%%%", "[<", "AM/PM", ".", "#/0", "@@"})
        for (const double v : {0.0, -1.0, 1e300, 1e-300, 0.5, 2958465.0}) CHECK(number_shown(v, f).size() < 2000);
}

} // namespace

int main() {
    numbers();
    excel();
    open_document();
    broken();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
