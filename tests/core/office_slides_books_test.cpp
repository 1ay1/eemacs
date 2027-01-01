// eemacs::office — slides (PowerPoint's, OpenDocument's) and books (EPUB, FB2), as Markdown.

#include <eemacs/office/office.hpp>

#include "office_test.hpp"

#include <cstdio>
#include <string>

using namespace office_test;

namespace {

int g_checks = 0, g_failed = 0;
std::string g_last;
void check(bool ok, const char* what, int line) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    std::printf("line %d: %s\n%s\n", line, what, g_last.c_str());
}
#define CHECK(x) check((x), #x, __LINE__)

const Folder g_folder;
const std::string kDot("\x89PNG\r\n\x1a\n a picture", 18);

const std::string& shown(const std::string& name, std::string_view bytes) {
    try { g_last = eemacs::office::document(g_folder.file(name, bytes), g_folder.at.string()); }
    catch (const eemacs::office::Trouble& e) { g_last = std::string("trouble: ") + e.what(); }
    return g_last;
}
bool has(std::string_view s) { return g_last.contains(s); }

Parts slides() {
    const std::string rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";
    const auto links = [&](const std::string& s) { return "<Relationships>" + s + "</Relationships>"; };
    const auto link = [&](const char* id, const char* type, const char* to, const char* more = "") { return "<Relationship Id=\"" + std::string(id) + "\" Type=\"" + rel + type + "\" Target=\"" + to + "\"" + more + "/>"; };
    const auto box = [](const std::string& ph, const std::string& paras) { return "<p:sp><p:nvSpPr><p:cNvPr id=\"1\" name=\"x\"/><p:nvPr>" + ph + "</p:nvPr></p:nvSpPr><p:txBody>" + paras + "</p:txBody></p:sp>"; };
    const auto p = [](const std::string& t, const std::string& f = "", const std::string& r = "") { return "<a:p>" + f + "<a:r>" + r + "<a:t>" + t + "</a:t></a:r></a:p>"; };
    return {{"_rels/.rels", links(link("a", "officeDocument", "ppt/presentation.xml"))},
            {"ppt/presentation.xml", "<p:presentation><p:sldIdLst><p:sldId id=\"9\" r:id=\"two\"/><p:sldId id=\"8\" r:id=\"one\"/></p:sldIdLst></p:presentation>"},
            {"ppt/_rels/presentation.xml.rels", links(link("one", "slide", "slides/slide1.xml") + link("two", "slide", "slides/slide2.xml"))},
            {"ppt/slides/slide1.xml", "<p:sld show=\"0\"><p:cSld><p:spTree>" + box("", p("Loose words")) + "</p:spTree></p:cSld></p:sld>"},
            {"ppt/slides/slide2.xml", "<p:sld><p:cSld><p:spTree>" + box("<p:ph type=\"title\"/>", p("Our *Plan*")) +
             box("<p:ph idx=\"1\"/>", p("First") + p("Under it", "<a:pPr lvl=\"1\"/>") + p("Bold", "", "<a:rPr b=\"1\"/>") + p("Web", "", "<a:rPr><a:hlinkClick r:id=\"w\"/></a:rPr>")) + box("<p:ph type=\"sldNum\"/>", p("77")) +
             "<p:graphicFrame><a:graphic><a:graphicData><a:tbl><a:tr><a:tc><a:txBody>" + p("a") + "</a:txBody></a:tc><a:tc><a:txBody>" + p("b") + "</a:txBody></a:tc></a:tr></a:tbl></a:graphicData></a:graphic></p:graphicFrame>"
             "<p:pic><p:nvPicPr><p:cNvPr id=\"3\" name=\"n\" descr=\"A dot\"/></p:nvPicPr><p:blipFill><a:blip r:embed=\"pic\"/></p:blipFill><p:spPr><a:xfrm><a:ext cx=\"952500\" cy=\"476250\"/></a:xfrm></p:spPr></p:pic></p:spTree></p:cSld></p:sld>"},
            {"ppt/slides/_rels/slide2.xml.rels", links(link("pic", "image", "../media/dot.png") + link("w", "hyperlink", "https://e.org", " TargetMode=\"External\"") + link("n", "notesSlide", "../notesSlides/n.xml"))},
            {"ppt/notesSlides/n.xml", "<p:notes><p:cSld><p:spTree>" + box("<p:ph type=\"body\"/>", p("Say it slowly")) + "</p:spTree></p:cSld></p:notes>"},
            {"ppt/media/dot.png", kDot}};
}

void presentations() {
    static_cast<void>(shown("a.pptx", zip(slides())));
    CHECK(g_last.starts_with("# Our \\*Plan\\*\n"));
    CHECK(has("- First\n  - Under it\n- **Bold**\n- [Web](https://e.org)\n"));
    CHECK(has("| a | b |") && has("alt=\"A dot\" width=\"100\" height=\"50\"") && !has("\n77\n"));   // (a line of its own: the picture's folder has a process's number in its name)
    CHECK(has("<summary>Speaker notes</summary>\n\nSay it slowly"));
    CHECK(has("# Slide 2\n") && has("Slide 2, hidden") && has("Loose words") && g_last.find("Plan") < g_last.find("Loose"));

    static_cast<void>(shown("a.odp", zip({{"mimetype", "application/vnd.oasis.opendocument.presentation"},
        {"content.xml", "<office:document-content><office:body><office:presentation><draw:page><draw:frame presentation:class=\"title\"><draw:text-box><text:p>Start</text:p></draw:text-box></draw:frame>"
         "<draw:frame><draw:text-box><text:list><text:list-item><text:p>one</text:p></text:list-item></text:list></draw:text-box></draw:frame>"
         "<presentation:notes><draw:frame><draw:text-box><text:p>aside</text:p></draw:text-box></draw:frame></presentation:notes></draw:page></office:presentation></office:body></office:document-content>"}})));
    CHECK(g_last.starts_with("# Start\n") && has("- one\n") && has("Speaker notes</summary>\n\naside"));
}

Parts book() {
    return {{"mimetype", "application/epub+zip"},
            {"META-INF/container.xml", "<container><rootfiles><rootfile full-path=\"OPS/book.opf\"/></rootfiles></container>"},
            {"OPS/book.opf", "<package><metadata><dc:title>A Book</dc:title><dc:creator>Ada</dc:creator><meta name=\"cover\" content=\"c\"/></metadata><manifest><item id=\"b\" href=\"two%20.xhtml\" media-type=\"application/xhtml+xml\"/>"
             "<item id=\"a\" href=\"one.xhtml\" media-type=\"application/xhtml+xml\"/><item id=\"n\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/><item id=\"c\" href=\"img/c.png\" media-type=\"image/png\"/></manifest>"
             "<spine><itemref idref=\"a\"/><itemref idref=\"b\"/></spine></package>"},
            {"OPS/toc.ncx", "<ncx><navMap><navPoint><navLabel><text>Chapter One</text></navLabel><content src=\"one.xhtml\"/><navPoint><navLabel><text>Deeper</text></navLabel><content src=\"two%20.xhtml#x\"/></navPoint></navPoint></navMap></ncx>"},
            {"OPS/one.xhtml", "<html><head><title>no</title></head><body><h1>One</h1><p>Some\n <b>bold</b> and <i>slanted</i>&nbsp;words<br/>here. <a href=\"two%20.xhtml#x\">on</a></p><ul><li>a<ul><li>b</li></ul></li><li><p>c</p></li></ul>"
             "<blockquote><p>said</p></blockquote><pre>x  y\n z</pre><table><tr><th>h</th></tr><tr><td>d</td></tr></table><script>bad()</script></body></html>"},
            {"OPS/two .xhtml", "<html><body><section id=\"x\"><h2>Two</h2><p><img src=\"img/c.png\" alt=\"dot\"/></p></section></body></html>"},
            {"OPS/img/c.png", kDot}};
}

void books() {
    static_cast<void>(shown("a.epub", zip(book())));
    CHECK(g_last.starts_with("# A Book\n\n*Ada*\n") && has("alt=\"The cover\""));
    CHECK(has("- [Chapter One](#part1)\n  - [Deeper](#part2-x)\n"));
    CHECK(has("# One\n\nSome **bold** and ") && has("[on](#part2-x)") && has("<a id=\"part2-x\"></a>") && !has("bad()"));
    CHECK(has("- a\n  - b\n- c\n") && has("> said\n") && has("```\nx  y\n z\n```") && has("| h |\n| --- |\n| d |"));
    CHECK(g_last.find("# One") < g_last.find("## Two") && has("alt=\"dot\""));

    static_cast<void>(shown("a.fb2", "<?xml version=\"1.0\" encoding=\"utf-8\"?><FictionBook><description><title-info><book-title>Tale</book-title><author><first-name>A</first-name><last-name>B</last-name></author></title-info></description>"
        "<body><section><title><p>Part 1</p></title><p>It <emphasis>was</emphasis> so<a l:href=\"#n1\">1</a>.</p><poem><stanza><v>one</v><v>two</v></stanza></poem></section></body><body name=\"notes\"><section id=\"n1\"><p>Truly.</p></section></body></FictionBook>"));
    CHECK(g_last.starts_with("# Tale\n\n*A B*\n") && has("Part 1") && has("It *was* so[1](#n1).") && has("one<br>two") && has("<a id=\"n1\"></a>"));
}

void broken() {
    for (const auto& [name, whole] : {std::pair{std::string("c.pptx"), zip(slides())}, std::pair{std::string("c.epub"), zip(book())}})
        for (std::size_t n = 0; n < whole.size(); n += 13) CHECK(!shown(name, std::string_view(whole).substr(0, n)).empty());
    std::string deep;
    for (int i = 0; i < 30000; ++i) deep += "<div><ul><li><blockquote>";
    Parts b = book();
    b[4].second = "<html><body>" + deep + "x";
    CHECK(!shown("deep.epub", zip(b)).empty());
    CHECK(shown("no.fb2", "<x/>").starts_with("trouble: "));
}

} // namespace

int main() {
    presentations();
    books();
    broken();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
