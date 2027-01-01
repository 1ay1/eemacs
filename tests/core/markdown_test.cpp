// eemacs::core — Markdown: the CommonMark specification's own examples, what
// GitHub adds, the HTML of a README, a page of HTML, and texts nobody meant.
//
//   markdown_test DIR        DIR: tests/core/data

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include <eemacs/core/markdown.hpp>

#include "../../src/core/markdown_tree.hpp"

namespace md = eemacs::core::markdown;
using K = md::Block::Kind;

namespace {

int g_failed = 0, g_checks = 0;
#define CHECK(...) (++g_checks, (__VA_ARGS__) ? void() : (++g_failed, (void)std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__)))

/// Every example of the specification, to the letter.
void test_commonmark(const std::string& dir) {
    std::ifstream f(dir + "/commonmark.txt", std::ios::binary);
    const std::string all((std::istreambuf_iterator<char>(f)), {});
    int n = 0;
    for (std::size_t at = all.find("\n@@ "); at != std::string::npos;) {
        const auto line = all.find('\n', at + 1), html = all.find("\n@=\n", line), next = all.find("\n@@", html + 3);
        const auto name = all.substr(at + 4, line - at - 4);
        const auto text = all.substr(line + 1, html - line), want = all.substr(html + 4, next + 1 - html - 4);
        const auto got = md::tree::html(md::tree::read(text, {.github = false}));
        ++g_checks;
        if (got != want) ++g_failed, std::printf("  FAIL example %s\n    text %s\n    want %s\n    got  %s\n", name.c_str(), text.c_str(), want.c_str(), got.c_str());
        ++n;
        at = all.compare(next, 4, "\n@@ ") == 0 ? next : std::string::npos;
    }
    std::printf("commonmark: %d examples\n", n);
    CHECK(n == 652);
}

[[nodiscard]] std::string words(const std::vector<md::Span>& l) {
    std::string s;
    for (const auto& x : l) s += x.text;
    return s;
}

void test_github() {
    std::printf("github: tables, tasks, notes, alerts, maths\n");
    const auto html = [](std::string_view s) { return md::tree::html(md::tree::read(s)); };
    CHECK(html("~~a~~ ~b~ ~~~c~~~") == "<p><del>a</del> <del>b</del> ~~~c~~~</p>\n");
    CHECK(html("see https://x.org/a_(b). www.y.org me@z.io") ==
          "<p>see <a href=\"https://x.org/a_(b)\">https://x.org/a_(b)</a>. <a href=\"http://www.y.org\">www.y.org</a> <a href=\"mailto:me@z.io\">me@z.io</a></p>\n");
    CHECK(html("| a | b |\n|:-:|--:|\n| `x\\|y` | 2 |") ==
          "<table>\n<thead>\n<tr>\n<th align=\"center\">a</th>\n<th align=\"right\">b</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n<td align=\"center\"><code>x|y</code></td>\n<td align=\"right\">2</td>\n</tr>\n</tbody>\n</table>\n");
    CHECK(html(":rocket: :no_such_one: 10:30:15") == "<p>\U0001F680 :no_such_one: 10:30:15</p>\n");
    CHECK(html("==hot== but a == b and c==d") == "<p><mark>hot</mark> but a == b and c==d</p>\n");
    // maths, and what is money or a shell's name
    const auto maths = [](std::string_view s) { int n = 0; for (const auto& x : md::inline_spans(s)) n += x.math; return n; };
    CHECK(maths("$x^2$ and $$y$$ and $`z`$ and \\(a^2\\)") == 4);
    CHECK(maths("it costs $5 and $10, $HOME/$USER, a$b$c, \\$x\\$ and \\(not maths\\)") == 0);
    const auto m = md::parse("$$\na = b\n$$\n\n```math\nc\n```\n\n\\[\nd\n\\]\n");
    CHECK(m.size() == 3 && m[0].kind == K::math && m[0].text == "a = b" && m[1].kind == K::math && m[1].text == "c" && m[2].text == "d");
    // notes are numbered as they are meant, and one nobody means is not shown
    const auto n = md::parse("a[^two] b[^one] c[^two] d[^none]\n\n[^one]: first\n[^two]: second\n\n    more of it\n\n[^idle]: nobody\n");
    CHECK(n.size() == 5 && n[0].spans[1].text == "1" && n[0].spans[1].link == "#fn-two" && n[0].spans[1].lift == 1);
    CHECK(n.size() == 5 && n[1].kind == K::rule && n[2].marker == "1." && n[2].anchor == "fn-two" && n[3].indent == 1 && words(n[3].spans) == "more of it" && n[4].anchor == "fn-one");
    CHECK(words(n[0].spans).ends_with("d[^none]"));
    const auto a = md::parse("> [!TIP]\n> do *this*\n>\n> - and\n\n> [!nope]\n> x\n");
    CHECK(a.size() == 3 && a[0].alert == "tip" && a[0].kind == K::quote && a[1].alert == "tip" && a[1].kind == K::item && a[2].alert.empty());
    const auto t = md::parse("- [ ] a\n- [x] b\n  1. c\n\n     under c\n- d\n");
    CHECK(t.size() == 5 && t[0].marker == "\u2610" && t[1].marker == "\u2611" && t[2].marker == "1." && t[2].level == 1 && t[3].indent == 2 && t[4].marker == "\u2022");
    // front matter is not the document's, and a rule is no front matter
    CHECK(md::parse("---\ntitle: x\n---\n# A\n").size() == 1 && md::parse("---\ntitle: x\n---\n# A\n")[0].line == 3);
    CHECK(md::parse("---\n\ntext\n\n---\n").size() == 3);
    const auto s = md::parse("# Getting started!\n# Getting started\n## `code` & Ünï\n");
    CHECK(s.size() == 3 && s[0].anchor == "getting-started" && s[1].anchor == "getting-started-1" && s[2].anchor == "code--ünï");
}

void test_readme() {
    std::printf("html: what a README is written with\n");
    const auto d = md::parse("<div align=\"center\">\n  <a href=\"http://x.y\"><img src=\"logo.png\" alt=\"Logo\" width=\"80\"></a>\n\n<h1>The <b>Name</b></h1>\n\n[![badge](b.svg)](http://b)\n\n</div>\n\nplain\n");
    CHECK(d.size() == 4);
    if (d.size() == 4) {
        CHECK(d[0].side == 'c' && d[0].spans.size() == 1 && d[0].spans[0].image && d[0].spans[0].w == 80 && d[0].spans[0].to == "http://x.y" && d[0].spans[0].link == "logo.png");
        CHECK(d[1].kind == K::heading && d[1].level == 1 && d[1].side == 'c' && d[1].anchor == "the-name" && d[1].spans[1].bold);
        CHECK(d[2].side == 'c' && d[2].spans[0].image && d[2].spans[0].to == "http://b" && d[3].side == 'l');
    }
    const auto f = md::parse("<details>\n<summary>More <i>here</i></summary>\n\n## In it\n\n<details open><summary>Deeper</summary>\n\ntext\n\n</details>\n\n</details>\n\nafter\n");
    CHECK(f.size() == 5);
    if (f.size() == 5) {
        CHECK(f[0].kind == K::fold && !f[0].open && words(f[0].spans) == "More here" && f[1].fold == 0 && f[2].kind == K::fold && f[2].open && f[2].fold == 0);
        CHECK(f[3].fold == 2 && f[4].fold == -1);
    }
    const auto t = md::parse("<table><tr><th>A</th><th align=right>B</th></tr>\n<tr><td>\n\n**one** and `two`\n\n</td><td>2</td></tr></table>\n\n<table><tr><td>x</td></tr></table>");
    CHECK(t.size() == 2 && t[0].kind == K::table && t[0].rows.size() == 2 && t[0].rows[1][0][0].bold && !t[0].plain_head && t[1].plain_head);
    const auto bare = md::parse("|  |  |\n| --- | --- |\n| a | b |\n");
    CHECK(bare.size() == 1 && bare[0].plain_head && bare[0].rows.size() == 1 && bare[0].rows[0][0][0].text == "a");
    const auto p = md::parse("<picture>\n<source media=\"(prefers-color-scheme: dark)\" srcset=\"dark.png 2x\">\n<img src=\"light.png\" width=\"50%\">\n</picture>\n");
    CHECK(p.size() == 1 && p[0].spans.size() == 1 && p[0].spans[0].dark == "dark.png" && p[0].spans[0].percent && p[0].spans[0].w == 50);
    const auto w = md::parse("H<sub>2</sub>O <kbd>Esc</kbd> <u>u</u> x<br>y <span style=\"color:red\">z</span><!-- not said -->\n<script>no()</script>\n");
    CHECK(!w.empty() && w[0].spans[1].lift == -1 && words(w[0].spans).starts_with("H2O Esc u x\ny z") && !words(w[0].spans).contains("not said"));
    const auto l = md::parse("<ul>\n<li>a</li>\n<li>b\n<ol><li>c</li></ol></li>\n</ul>\n<a name=\"here\"></a>\n\ntext\n");
    CHECK(l.size() == 4 && l[0].marker == "\u2022" && l[2].marker == "1." && l[2].level == 1 && l[3].names.size() == 1 && l[3].names[0] == "here");
}

void test_page() {
    std::printf("page: a document as HTML\n");
    const auto p = md::page("# T & t\n\n```py\nx = '<b>'\n```\n\n- [x] done\n\n> [!NOTE]\n> n\n\n![p](pic.png) and [t](#t--t)\n", {.title = "file", .picture = [](std::string_view f) { return f == "pic.png" ? std::string("data:image/png;base64,AA==") : std::string(); }});
    CHECK(p.starts_with("<!doctype html>") && p.contains("<title>T &amp; t</title>") && p.contains("<h1 id=\"t--t\">"));
    CHECK(p.contains("&lt;b&gt;") && !p.contains("'<b>'") && p.contains("checked=\"\"") && p.contains("class=\"alert note\"") && p.contains("src=\"data:image/png;base64,AA==\""));
}

/// Text is typed: anything may be there, and it must be read at once.
void test_anything(const std::string& dir) {
    std::printf("anything: no text is too odd\n");
    std::ifstream f(dir + "/commonmark.txt", std::ios::binary);
    const std::string all((std::istreambuf_iterator<char>(f)), {});
    static constexpr const char* kBits[] = {"<div align=center>", "</div>", "<details>", "<summary>", "</details>", "> ", "- ", "1. ", "```", "$$", "$", "`", "**", "_", "[", "](", "![", "<table>", "<tr>", "<td>",
                                            "</table>", "\n", "\n\n", "    ", "\t", "|", "|--|", "[^1]", "[^1]: ", "&amp;", "\\", "<", "~~", "==", "<li>", "<ul>", "</ul>", "<pre>", "\xE2", "a ", "b"};
    std::mt19937 r(7);
    const auto now = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [&](auto from) { return std::chrono::duration<double, std::milli>(now() - from).count(); };
    const auto start = now();
    bool folds = true;
    for (int n = 0; n < 20000 && ms(start) < 8000; ++n) {
        std::string s = n % 2 ? all.substr(r() % all.size(), r() % 2000) : std::string();
        for (unsigned k = 0, m = r() % 60; k < m; ++k) s.insert(n % 2 ? r() % (s.size() + 1) : s.size(), kBits[r() % std::size(kBits)]);
        const auto d = md::parse(s);
        for (const auto& b : d) folds &= b.fold < static_cast<int>(d.size()) && (b.fold < 0 || d[static_cast<std::size_t>(b.fold)].kind == K::fold);
    }
    CHECK(folds);
    // what nests without end, or never closes: not deeper than the stack, and not in the square of its length
    for (const char* bit : {"> ", "- ", "[", "![", "[a](", "`", "<", "*a ", "_a*b ", "**a a** ", "$a", "|a", "<div>", "<ul><li>", "<details>", "&", "a**b"}) {
        std::string s;
        while (s.size() < 60000) s += bit;
        const auto from = now();
        (void)md::parse(s);
        const double took = ms(from);
        if (took > 3000) std::printf("  %s: %.0f ms\n", bit, took);
        CHECK(took < 3000);
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : EEMACS_TEST_DATA;
    test_commonmark(dir);
    test_github();
    test_readme();
    test_page();
    test_anything(dir);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
