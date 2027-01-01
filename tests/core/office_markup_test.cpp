// eemacs::office — texts with signs in them (Org, reStructuredText), as Markdown.

#include <eemacs/office/office.hpp>

#include <cstdio>
#include <string>
#include <string_view>

namespace {

int g_checks = 0, g_failed = 0;
void check(bool ok, const char* what, int line) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    std::printf("line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

std::string g_shown;
/// Is `want` in what `text` is shown as?
bool has(const char* name, std::string_view text, std::string_view want) {
    g_shown = eemacs::office::text_document(name, text);
    if (g_shown.contains(want)) return true;
    std::printf("--- no \"%.*s\" in:\n%s---\n", static_cast<int>(want.size()), want.data(), g_shown.c_str());
    return false;
}
bool org(std::string_view text, std::string_view want) { return has("a.org", text, want); }
bool rst(std::string_view text, std::string_view want) { return has("a.rst", text, want); }

void org_words() {
    CHECK(org("*bold* /it/ _under_ +gone+ =code= ~x~\n", "**bold** *it* <u>under</u> ~~gone~~ `code` `x`"));
    CHECK(org("a/b/c and 2 * 3 * 4\n", "a/b/c and 2 \\* 3 \\* 4"));
    CHECK(org("[[https://a.org][A /site/]] and https://b.org.\n", "[A <i>site</i>](https://a.org) and [https://b.org](https://b.org)."));
    CHECK(org("[[file:cat.png]]\n", "<img src=\"cat.png\""));
    CHECK(org("\\alpha \\to x^2, a_{ij}, my_name\n", "α → x<sup>2</sup>, a<sub>ij</sub>, my_name"));
    CHECK(org("So $e^x$ costs $5 or $6.\n", "So $e^x$ costs \\$5 or \\$6."));
    CHECK(org("On <2024-05-01 Wed>\n", "On 2024-05-01 Wed"));
    CHECK(org("Say[fn:1] it[fn::inline]\n\n[fn:1] The note\n", "Say[^1] it[^here-1]"));
    CHECK(g_shown.contains("[^1]: The note") && g_shown.contains("[^here-1]: inline"));
    CHECK(org("#+macro: hi Hello $1!\n{{{hi(you)}}}\n", "Hello you!"));
    CHECK(org("[[javascript:alert(1)][x]]\n", "x") && !g_shown.contains("javascript"));
}

void org_blocks() {
    CHECK(org("#+title: T\n#+author: Me\n* One :a:b:\n** TODO [#A] Two\n", "# T\n\n*Me*"));
    CHECK(g_shown.contains("One <sub>a, b</sub>") && g_shown.contains("`TODO` `A` Two"));
    CHECK(org("* Here\ntext\n* There\n[[*Here][go]]\n", "[go](#to-here)") && g_shown.contains("<a id=\"to-here\"></a>Here"));
    CHECK(org("- a\n  - b\n    more\n- [X] c\n- term :: what\n", "- a\n  - b more\n- [x] c\n- **term** — what"));
    CHECK(org("3. a\n4. b\n", "3. a\n4. b"));
    CHECK(org("#+begin_src python\n  if x:\n      ,* y\n#+end_src\n", "```python\nif x:\n    * y\n```"));
    CHECK(org("#+BEGIN_QUOTE\nq\n#+END_QUOTE\n", "> q"));
    CHECK(org("| a | b |\n|---+---|\n| 1 | [[x][y | z]] |\n", "| a | b |\n| --- | --- |\n| 1 |"));
    CHECK(org(": fixed\n:   here\n", "```\nfixed\n  here\n```"));
    CHECK(org("* A\n:PROPERTIES:\n:X: 1\n:END:\nDEADLINE: <2024-01-02 Tue>\nb\n", "*Due 2024-01-02 Tue*") && !g_shown.contains("PROPERTIES"));
    CHECK(org("# a remark\n#+begin_comment\nno\n#+end_comment\nyes\n", "yes") && !g_shown.contains("remark") && !g_shown.contains("no\n"));
    CHECK(org("#+begin_src c\nnever ends\n", "never ends"));
    CHECK(org("", "*This file is empty.*"));
}

void rst_words() {
    CHECK(rst("*it* **bold** ``x = 1`` `ref`\n", "*it* **bold** `x = 1` *ref*"));
    CHECK(rst("2*3*4 and \\*no\\*\n", "2\\*3\\*4 and \\*no\\*"));
    CHECK(rst("`A site <https://a.org>`_, Py_ and `two words`_.\n\n.. _Py: https://python.org\n.. _two words: https://b.org\n", "[A site](https://a.org), [Py](https://python.org) and [two words](https://b.org)."));
    CHECK(rst("`one`__ `two`__\n\n__ https://1.org\n__ https://2.org\n", "[one](https://1.org) [two](https://2.org)"));
    CHECK(rst(":func:`~os.path.join` :math:`x^2` H\\ :sub:`2`\\ O :pep:`8`\n", "`join()` $x^2$ H<sub>2</sub>O [PEP 8](https://peps.python.org/pep-0008/)"));
    CHECK(rst("See [1]_ and [#]_\n\n.. [1] First\n.. [#] Second\n", "See [^1] and [^auto1]") && g_shown.contains("[^1]: First") && g_shown.contains("[^auto1]: Second"));
    CHECK(rst("In |v| out\n\n.. |v| replace:: 3.2\n", "In 3.2 out"));
    CHECK(rst("See |a*b| *now*\n\n.. |a*b| replace:: the *product*\n", "See the *product* *now*"));
    CHECK(rst("**bold *both* ``x``** *it **both** \\*args*\n", "**bold** ***both*** <b>`x`</b> *it* ***both*** <i>\\*args</i>"));
}

void rst_blocks() {
    CHECK(rst("===\nTop\n===\n\nIn\n--\n\nDeep\n~~~~\n\nIn2\n---\n", "</a>Top") && g_shown.contains("## <a id=\"to-in\"></a>In\n") && g_shown.contains("### <a id=\"to-deep\"></a>Deep") && g_shown.contains("\n## <a id=\"to-in2\"></a>In2"));
    CHECK(rst("- a\n\n  - b\n\n- c\n", "- a\n  - b\n") && g_shown.contains("- c"));
    CHECK(rst("#. a\n#. b\n", "1. a\n2. b"));
    CHECK(rst("Look::\n\n    x = *1*\n\nafter\n", "Look:\n\n```\nx = *1*\n```\n\nafter"));
    CHECK(rst(".. code-block:: python\n   :linenos:\n\n   if x:\n       y\n", "```python\nif x:\n    y\n```"));
    CHECK(rst(".. note:: Mind\n   this\n\n   And that\n", "> [!NOTE]\n> Mind this"));
    CHECK(rst(".. image:: a.png\n   :alt: A cat\n   :width: 200px\n", "<img src=\"a.png\" alt=\"A cat\" width=\"200\">"));
    CHECK(rst("=== ===\na   b\n=== ===\n1   2\n    3\n=== ===\n", "| a | b |\n| --- | --- |\n| 1 | 2 3 |"));
    CHECK(rst("=== ===\nInputs\n=== ===\n1   2\n=== ===\n", "| Inputs |  |\n| --- | --- |\n| 1 | 2 |"));
    CHECK(rst("A \"*\" and *b*, `c`__\n\n__ d_\n\n.. _d: https://d.org\n", "A \"\\*\" and *b*, [c](https://d.org)"));
    CHECK(rst("+---+-----+\n| a | b   |\n+===+=====+\n| 1 | - x |\n+---+-----+\n", "| a | b |\n| --- | --- |\n| 1 | • x |"));
    CHECK(rst(".. list-table::\n\n   * - a\n     - b\n   * - 1\n     - 2\n", "| a | b |\n| --- | --- |\n| 1 | 2 |"));
    CHECK(rst(".. csv-table::\n   :header: \"a\", \"b, c\"\n\n   1, \"2\"\n", "| a | b, c |\n| --- | --- |\n| 1 | 2 |"));
    CHECK(rst("word\n    what it is\n", "**word**\n\n<dl><dd>\n\nwhat it is\n\n</dd></dl>"));
    CHECK(rst(".. _here:\n\nPlace\n=====\n\n:ref:`here`\n", "[Place](#at-here)") && g_shown.contains("<a id=\"at-here\"></a>"));
    CHECK(rst(".. a remark\n   goes on\n\nyes\n", "yes") && !g_shown.contains("remark"));
    CHECK(rst(".. py:function:: f(x)\n\n   Does it\n", "`f(x)`\n\n<dl><dd>\n\nDoes it"));
}

/// Files made to break it end, and soon.
void hostile() {
    std::string deep, stars, open;
    for (int i = 0; i < 3000; ++i) deep += std::string(static_cast<std::size_t>(i % 500), ' ') + "- x\n", stars += "*a /b _c ", open += "[[a][";
    for (const char* name : {"a.org", "a.rst"}) {
        CHECK(!eemacs::office::text_document(name, deep).empty());
        CHECK(!eemacs::office::text_document(name, stars).empty());
        CHECK(!eemacs::office::text_document(name, open).empty());
        CHECK(!eemacs::office::text_document(name, std::string(200, '`') + "\n\n.. \n..\n.. |\n.. _\n.. [\n|\n+\n").empty());
    }
    std::string twice = "|n0|\n\n";   // each stands for two of the next
    for (int i = 0; i < 38; ++i) { const std::string next = "|n" + std::to_string(i + 1) + "|"; twice += ".. |n" + std::to_string(i) + "| replace:: " + next + " " + next + "\n"; }
    CHECK(eemacs::office::text_document("a.rst", twice).size() < (4 << 20));
    CHECK(eemacs::office::text_document("a.txt", "x").empty());
}

} // namespace

int main() {
    org_words(), org_blocks(), rst_words(), rst_blocks(), hostile();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
