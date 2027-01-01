// eemacs::office — Word's documents and OpenDocument's, as Markdown.

#include <eemacs/office/office.hpp>

#include "office_test.hpp"

#include <cstdio>
#include <string>

using namespace office_test;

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

std::string shown(const std::string& name, std::string_view bytes) {
    try { return eemacs::office::document(g_folder.file(name, bytes), g_folder.at.string()); }
    catch (const eemacs::office::Trouble& e) { return std::string("trouble: ") + e.what(); }
}

const std::string kDot("\x89PNG\r\n\x1a\n a picture", 18);

std::string word(const std::string& body, const Parts& more = {}) {
    const std::string rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";
    Parts p{{"[Content_Types].xml", "<Types/>"},
            {"_rels/.rels", "<Relationships><Relationship Id=\"rId1\" Type=\"" + rel + "officeDocument\" Target=\"word/document.xml\"/></Relationships>"},
            {"word/_rels/document.xml.rels", "<Relationships><Relationship Id=\"s\" Type=\"" + rel + "styles\" Target=\"styles.xml\"/><Relationship Id=\"n\" Type=\"" + rel + "numbering\" Target=\"numbering.xml\"/>"
             "<Relationship Id=\"f\" Type=\"" + rel + "footnotes\" Target=\"footnotes.xml\"/><Relationship Id=\"c\" Type=\"" + rel + "comments\" Target=\"comments.xml\"/>"
             "<Relationship Id=\"web\" Type=\"" + rel + "hyperlink\" Target=\"https://example.com/a?b=1&amp;c=2\" TargetMode=\"External\"/><Relationship Id=\"pic\" Type=\"" + rel + "image\" Target=\"media/dot.png\"/></Relationships>"},
            {"word/media/dot.png", kDot},
            {"word/styles.xml", "<w:styles><w:style w:type=\"paragraph\" w:styleId=\"H1\"><w:name w:val=\"heading 1\"/><w:rPr><w:b/></w:rPr></w:style>"
             "<w:style w:type=\"paragraph\" w:styleId=\"Mine\"><w:name w:val=\"My Heading\"/><w:basedOn w:val=\"H1\"/></w:style>"
             "<w:style w:type=\"paragraph\" w:styleId=\"T1\"><w:name w:val=\"toc 1\"/></w:style></w:styles>"},
            {"word/numbering.xml", "<w:numbering><w:abstractNum w:abstractNumId=\"0\"><w:lvl w:ilvl=\"0\"><w:start w:val=\"1\"/><w:numFmt w:val=\"decimal\"/><w:lvlText w:val=\"%1.\"/></w:lvl>"
             "<w:lvl w:ilvl=\"1\"><w:start w:val=\"1\"/><w:numFmt w:val=\"lowerLetter\"/><w:lvlText w:val=\"%2)\"/></w:lvl></w:abstractNum>"
             "<w:abstractNum w:abstractNumId=\"1\"><w:lvl w:ilvl=\"0\"><w:numFmt w:val=\"bullet\"/><w:lvlText w:val=\"x\"/></w:lvl><w:lvl w:ilvl=\"1\"><w:numFmt w:val=\"bullet\"/></w:lvl></w:abstractNum>"
             "<w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num><w:num w:numId=\"2\"><w:abstractNumId w:val=\"1\"/></w:num></w:numbering>"},
            {"word/footnotes.xml", "<w:footnotes><w:footnote w:type=\"separator\" w:id=\"0\"><w:p/></w:footnote><w:footnote w:id=\"2\"><w:p><w:r><w:t>Said below.</w:t></w:r></w:p></w:footnote></w:footnotes>"},
            {"word/comments.xml", "<w:comments><w:comment w:id=\"5\" w:author=\"Ada\" w:date=\"2024-03-01T10:00:00Z\"><w:p><w:r><w:t>Really?</w:t></w:r></w:p></w:comment></w:comments>"},
            {"word/document.xml", "<?xml version=\"1.0\"?><w:document><w:body>" + body + "</w:body></w:document>"}};
    for (const auto& m : more) { for (auto& [name, data] : p) if (name == m.first) data = m.second; }
    return zip(p);
}
std::string para(const std::string& runs, const std::string& props = "") { return "<w:p>" + (props.empty() ? "" : "<w:pPr>" + props + "</w:pPr>") + runs + "</w:p>"; }
std::string run(const std::string& words, const std::string& props = "") { return "<w:r>" + (props.empty() ? "" : "<w:rPr>" + props + "</w:rPr>") + "<w:t xml:space=\"preserve\">" + words + "</w:t></w:r>"; }
std::string listed(const std::string& words, int list, int level) { return para(run(words), "<w:numPr><w:ilvl w:val=\"" + std::to_string(level) + "\"/><w:numId w:val=\"" + std::to_string(list) + "\"/></w:numPr>"); }

void words() {
    const auto w = [](const std::string& body) { return shown("a.docx", word(body)); };
    CHECK(w(para(run("Hello"), "<w:pStyle w:val=\"H1\"/>") + para(run("There"), "<w:pStyle w:val=\"Mine\"/>")) == "# Hello\n\n# There\n");
    CHECK(w(para(run("one ") + run("bold", "<w:b/>") + run(" and ") + run("slanted", "<w:i/>") + run("."))) == "one **bold** and *slanted*.\n");
    CHECK(w(para(run("half", "<w:b/>") + run("way"))) == "<b>half</b>way\n");
    CHECK(w(para(run("off", "<w:b w:val=\"0\"/>"))) == "off\n");
    CHECK(w(para(run("2") + run("nd", "<w:vertAlign w:val=\"superscript\"/>"))) == "2<sup>nd</sup>\n");
    CHECK(w(para(run("a * b_c _d_ &lt;tag&gt; [x] $5"))) == "a \\* b_c \\_d\\_ \\<tag> \\[x\\] \\$5\n");
    CHECK(w(para(run("1. not a list")) + para(run("# nor a heading"))) == "1\\. not a list\n\n\\# nor a heading\n");
    CHECK(w(para("<w:hyperlink r:id=\"web\">" + run("a page") + "</w:hyperlink>")) == "[a page](https://example.com/a?b=1&c=2)\n");
    CHECK(w(para("<w:r><w:fldChar w:fldCharType=\"begin\"/></w:r><w:r><w:instrText> HYPERLINK \"https://e.org\" </w:instrText></w:r><w:r><w:fldChar w:fldCharType=\"separate\"/></w:r>" + run("e") +
                 "<w:r><w:fldChar w:fldCharType=\"end\"/></w:r>" + run(" after"))) == "[e](https://e.org) after\n");
    CHECK(w(para("<w:bookmarkStart w:name=\"m\"/>" + run("My Part"), "<w:pStyle w:val=\"H1\"/>") + para("<w:hyperlink w:anchor=\"m\">" + run("there") + "</w:hyperlink>")) == "# My Part\n\n[there](#my-part)\n");
    CHECK(w(para(run("contents 3"), "<w:pStyle w:val=\"T1\"/>") + para(run("x"))) == "x\n");
    CHECK(w(para(run("x = 1;", "<w:rFonts w:ascii=\"Consolas\"/>")) + para(run("y = 2;", "<w:rFonts w:ascii=\"Consolas\"/>"))) == "```\nx = 1;\ny = 2;\n```\n");
    CHECK(w(para(run("a") + "<w:r><w:br w:type=\"page\"/></w:r>") + para(run("b"))) == "a\n\n---\n\nb\n");
}

void blocks() {
    const auto w = [](const std::string& body) { return shown("b.docx", word(body)); };
    CHECK(w(listed("one", 1, 0) + listed("two", 1, 0) + para(run("between")) + listed("three", 1, 0)) == "1. one\n2. two\n\nbetween\n\n3. three\n");
    CHECK(w(listed("a", 2, 0) + listed("b", 2, 1) + listed("c", 2, 0)) == "- a\n  - b\n- c\n");
    CHECK(w(listed("a", 1, 0) + listed("b", 1, 1)).contains("a)\u2002b"));
    const auto cell = [](const std::string& words, const std::string& props = "") { return "<w:tc><w:tcPr>" + props + "</w:tcPr>" + para(run(words)) + "</w:tc>"; };
    CHECK(w("<w:tbl><w:tr>" + cell("Name") + cell("Both", "<w:gridSpan w:val=\"2\"/>") + "</w:tr><w:tr>" + cell("a|b") + cell("1") + cell("2") + "</w:tr></w:tbl>") ==
          "| Name | Both |  |\n| --- | --- | --- |\n| a\\|b | 1 | 2 |\n");
    CHECK(w("<w:tbl><w:tr>" + cell("A", "<w:vMerge w:val=\"restart\"/>") + cell("1") + "</w:tr><w:tr>" + cell("", "<w:vMerge/>") + cell("2") + "</w:tr></w:tbl>") == "| A | 1 |\n| --- | --- |\n|  | 2 |\n");
    const auto noted = w(para(run("Yes") + "<w:r><w:footnoteReference w:id=\"2\"/></w:r>"));
    CHECK(noted == "Yes[^2]\n\n[^2]: Said below.\n");
    const auto said = w(para(run("Sure") + "<w:r><w:commentReference w:id=\"5\"/></w:r>"));
    CHECK(said.contains("Sure\n") && said.contains("> **Ada** 2024-03-01\n>\n> Really?"));
    const auto changed = w(para(run("It is ") + "<w:del><w:r><w:delText>bad</w:delText></w:r></w:del><w:ins>" + run("good") + "</w:ins>"));
    CHECK(changed.contains("It is ~~bad~~<u>good</u>") || changed.contains("It is <s>bad</s><u>good</u>"));
    CHECK(changed.contains("nobody has accepted"));
    const auto pic = w(para("<w:r><w:drawing><wp:inline><wp:extent cx=\"952500\" cy=\"476250\"/><wp:docPr descr=\"A &quot;dot&quot;\"/><a:blip r:embed=\"pic\"/></wp:inline></w:drawing></w:r>"));
    CHECK(pic.contains("width=\"100\" height=\"50\"") && pic.contains("alt=\"A &quot;dot&quot;\"") && pic.contains(g_folder.at.string()));
}

void formulas() {
    const auto m = [](const std::string& in) { return shown("m.docx", word(para("<m:oMath>" + in + "</m:oMath>"))); };
    const auto r = [](const std::string& t) { return "<m:r><m:t>" + t + "</m:t></m:r>"; };
    CHECK(m("<m:f><m:num>" + r("a") + "</m:num><m:den>" + r("b") + "</m:den></m:f>") == "$\\frac{a}{b}$\n");
    CHECK(m("<m:sSup><m:e>" + r("x") + "</m:e><m:sup>" + r("2") + "</m:sup></m:sSup>") == "$x^{2}$\n");
    CHECK(m("<m:rad><m:radPr><m:degHide m:val=\"1\"/></m:radPr><m:deg/><m:e>" + r("x") + "</m:e></m:rad>") == "$\\sqrt{x}$\n");
    CHECK(m("<m:nary><m:naryPr><m:chr m:val=\"\u2211\"/></m:naryPr><m:sub>" + r("i=0") + "</m:sub><m:sup>" + r("n") + "</m:sup><m:e>" + r("i") + "</m:e></m:nary>") == "$\\sum_{i=0}^{n} i$\n");
    CHECK(m("<m:d><m:e>" + r("x") + "</m:e></m:d>") == "$\\left( x \\right)$\n");
    CHECK(m("<m:func><m:fName>" + r("sin") + "</m:fName><m:e>" + r("x") + "</m:e></m:func>") == "$\\sin  x$\n");
}

void open_document() {
    const auto o = [](const std::string& body) {
        return shown("a.odt", zip({{"mimetype", "application/vnd.oasis.opendocument.text"},
                                   {"Pictures/dot.png", kDot},
                                   {"content.xml", "<office:document-content><office:automatic-styles><style:style style:name=\"B\"><style:text-properties fo:font-weight=\"bold\"/></style:style>"
                                    "<text:list-style style:name=\"N\"><text:list-level-style-number text:level=\"1\" style:num-format=\"1\" style:num-suffix=\".\"/></text:list-style></office:automatic-styles>"
                                    "<office:body><office:text>" + body + "</office:text></office:body></office:document-content>"}}));
    };
    CHECK(o("<text:h text:outline-level=\"2\">Part</text:h><text:p>so <text:span text:style-name=\"B\">bold</text:span><text:s text:c=\"2\"/>x</text:p>") == "## Part\n\nso **bold**  x\n");
    CHECK(o("<text:list text:style-name=\"N\"><text:list-item><text:p>a</text:p></text:list-item><text:list-item><text:p>b</text:p></text:list-item></text:list>") == "1. a\n2. b\n");
    CHECK(o("<text:list><text:list-item><text:p>a</text:p><text:list><text:list-item><text:p>b</text:p></text:list-item></text:list></text:list-item></text:list>") == "- a\n  - b\n");
    CHECK(o("<text:p>x<text:note><text:note-citation>1</text:note-citation><text:note-body><text:p>why</text:p></text:note-body></text:note></text:p>") == "x[^1]\n\n[^1]: why\n");
    CHECK(o("<table:table><table:table-row><table:table-cell><text:p>a</text:p></table:table-cell><table:table-cell table:number-columns-repeated=\"900\"/></table:table-row></table:table>").starts_with("| a |\n"));
    CHECK(o("<text:p><draw:frame svg:width=\"2.54cm\" svg:height=\"1in\"><draw:image xlink:href=\"Pictures/dot.png\"/></draw:frame></text:p>").contains("width=\"96\" height=\"96\""));
    CHECK(o("<text:h text:outline-level=\"1\">Top</text:h><text:p><text:a xlink:href=\"#Top|outline\">up</text:a></text:p>").contains("[up](#top)"));
}

void broken() {
    CHECK(shown("empty.docx", "") == "*This file is empty.*\n");
    CHECK(shown("no.docx", "just words").starts_with("trouble: "));
    CHECK(shown("old.docx", std::string("\xD0\xCF\x11\xE0 and more")).starts_with("trouble: "));
    CHECK(shown("none.docx", zip({{"a.txt", "x"}})).starts_with("trouble: "));
    const std::string whole = word(para(run("Hello there"), "<w:pStyle w:val=\"H1\"/>"));
    for (std::size_t n = 0; n < whole.size(); n += 7) CHECK(!shown("cut.docx", whole.substr(0, n)).empty());
    // tags left open, tags that close nothing
    CHECK(shown("open.docx", word("<w:p><w:r><w:t>one</w:t></w:p></w:sectPr><w:p><w:r><w:t>two")).contains("one"));
    std::string deep;
    for (int i = 0; i < 20000; ++i) deep += "<w:tbl><w:tr><w:tc>";
    CHECK(!shown("deep.docx", word(deep + para(run("x")))).empty());
    std::string loop = "<w:styles><w:style w:styleId=\"a\"><w:basedOn w:val=\"b\"/></w:style><w:style w:styleId=\"b\"><w:basedOn w:val=\"a\"/></w:style></w:styles>";
    CHECK(shown("loop.docx", word(para(run("x"), "<w:pStyle w:val=\"a\"/>"), {{"word/styles.xml", loop}})) == "x\n");
    CHECK(shown("js.docx", word(para("<w:r><w:fldChar w:fldCharType=\"begin\"/></w:r><w:r><w:instrText>HYPERLINK \"eemacs:play\"</w:instrText></w:r><w:r><w:fldChar w:fldCharType=\"separate\"/></w:r>" + run("e")))).contains("](eemacs:") == false);
    CHECK(shown("wide.odt", zip({{"mimetype", "application/vnd.oasis.opendocument.text"}, {"content.xml", "<office:document-content><office:body><office:text><table:table><table:table-row table:number-rows-repeated=\"99999999\">"
        "<table:table-cell table:number-columns-repeated=\"99999999\"><text:p>x</text:p></table:table-cell></table:table-row></table:table></office:text></office:body></office:document-content>"}})).size() < 50'000'000);
}

} // namespace

static void rich_text() {
    const std::string a = shown("a.rtf", "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fswiss Arial;}{\\f1\\fmodern Courier;}{\\f2\\fcharset204 Arial;}}"
        "{\\stylesheet{\\s1\\outlinelevel0 heading 1;}}{\\info{\\title Hidden}}\\pard\\s1 Garden\\par\\pard It {\\b was} caf\\'e9 \\u8364?5, {\\f2\\'c4\\'e0}{\\footnote Truly.}.\\par\n"
        "{\\field{\\*\\fldinst{HYPERLINK \"https://a.example/\"}}{\\fldrslt here}}{\\*\\unknown gone}\\par{\\listtext 1.\\tab}Dig\\par\\pard{\\f1 make it}\\par"
        "\\trowd\\pard\\intbl Bed\\cell Crop\\cell\\row\\pard\\intbl North\\cell Beans\\cell\\row\\pard End\\par}");
    const auto has = [&](std::string_view s) { return a.contains(s); };
    CHECK(a.starts_with("# Garden\n") && has("It **was** café €5, Да[^1].") && has("[^1]: Truly."));
    CHECK(has("[here](https://a.example/)") && has("1. Dig") && has("make it") && has("| North | Beans |") && has("End"));
    CHECK(!has("gone") && !has("Hidden") && !has("Arial"));
    for (const char* s : {"{\\rtf1", "{\\rtf1}}}}\\'", "{\\rtf1{\\pict\\bin99999 x", "{\\rtf1{\\footnote{\\footnote a}\\u55357?\\"}) CHECK(!shown("b.rtf", s).empty());
}

int main() {
    rich_text();
    words();
    blocks();
    formulas();
    open_document();
    broken();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
