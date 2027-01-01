// eemacs::core — math_figure: what a formula's SVG holds and where (its rects
// and the places of its glyphs are read back), and that nothing breaks it.

#include <eemacs/core/figure.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <random>
#include <string>
#include <vector>

using eemacs::core::Figure;
using eemacs::core::math_figure;

namespace {

int failed = 0;
#define CHECK(x)                                                                  \
    do {                                                                          \
        if (!(x)) ++failed, std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
    } while (0)

struct Rect { float x, y, w, h; };
struct Glyph { float x, y, scale; std::string id; };   // y: its baseline, down from the top
struct Seen { Figure f; std::vector<Rect> rects; std::vector<Glyph> glyphs; };

[[nodiscard]] float after(std::string_view s, std::string_view key, std::size_t from) {
    const auto at = s.find(key, from);
    return at == s.npos ? 0 : std::strtof(std::string(s.substr(at + key.size(), 24)).c_str(), nullptr);
}
[[nodiscard]] Seen see(std::string_view tex, bool display = true, float px = 100) {
    Seen s{.f = math_figure(tex, display, px, "#102030")};
    const std::string_view v = s.f.svg;
    for (auto i = v.find("<rect"); i != v.npos; i = v.find("<rect", i + 1))
        s.rects.push_back({after(v, " x=\"", i), after(v, " y=\"", i), after(v, " width=\"", i), after(v, " height=\"", i)});
    for (auto i = v.find("translate("); i != v.npos; i = v.find("translate(", i + 1)) {
        const auto space = v.find(' ', i), id = std::min(v.find("href=\"#", i), v.find("id=\"", i)), q = v.find('"', id) + 1;
        std::string name(v.substr(q, v.find('"', q) - q));
        if (name.starts_with('#')) name.erase(0, 1);
        s.glyphs.push_back({after(v, "translate(", i), after(v, " ", space), after(v, "scale(", i), std::move(name)});
    }
    return s;
}
[[nodiscard]] bool near(float a, float b, float by = 0.6f) { return std::abs(a - b) <= by; }
[[nodiscard]] bool clean(std::string_view tex) {
    const Figure f = math_figure(tex, true, 16, "#000");
    if (!f.ok() || !f.error.empty()) std::fprintf(stderr, "  %.*s: %s\n", static_cast<int>(tex.size()), tex.data(), f.error.c_str());
    return f.ok() && f.error.empty();
}

void figure() {
    CHECK(!math_figure("", true, 16, "#000").ok() && !math_figure("  % nothing", false, 16, "#000").ok());
    const auto x = see("x");
    CHECK(x.f.ok() && x.f.error.empty() && x.f.svg.starts_with("<svg xmlns=") && x.f.svg.ends_with("</svg>"));
    CHECK(x.f.w > 40 && x.f.w < 80 && x.f.baseline > 40 && x.f.h >= x.f.baseline);
    CHECK(x.f.svg.contains("#102030") && !x.f.svg.contains("<text"));
    CHECK(x.glyphs.size() == 1 && near(x.glyphs[0].y, x.f.baseline) && near(x.glyphs[0].scale, 0.1f, 0.001f));
    CHECK(near(see("x", true, 200).f.w, 2 * x.f.w, 1));
    CHECK(!math_figure("x", true, 16, "\"/><script>").svg.contains("script"));
}

void fractions() {
    const auto f = see(R"(\frac{a}{b})");
    CHECK(f.rects.size() == 1 && f.glyphs.size() == 2);
    if (f.rects.size() != 1 || f.glyphs.size() != 2) return;
    CHECK(near(f.rects[0].y + f.rects[0].h / 2, f.f.baseline - 25.8f));   // on the axis
    CHECK(f.glyphs[0].y < f.rects[0].y && f.glyphs[1].y > f.rects[0].y + f.rects[0].h);
    CHECK(f.glyphs[0].scale == f.glyphs[1].scale && f.glyphs[0].scale > see(R"(\frac{a}{b})", false).glyphs[0].scale);
    CHECK(see(R"(\dfrac{a}{b})", false).glyphs[0].scale == f.glyphs[0].scale);
    CHECK(see(R"(\binom{n}{k})").rects.empty() && see(R"({a \over b})").rects.size() == 1);
    CHECK(see(R"(\frac{a}{b})", false, 16).rects[0].h > 0.95f);   // not thinner than a pixel
}

void scripts() {
    const auto s = see("x^a_b");
    CHECK(s.glyphs.size() == 3);
    if (s.glyphs.size() != 3) return;
    CHECK(near(s.glyphs[1].scale, 0.07f, 0.001f) && s.glyphs[1].y < s.f.baseline && s.glyphs[2].y > s.f.baseline);
    CHECK(near(see("x^{a^b}").glyphs[2].scale, 0.055f, 0.001f));
    CHECK(see("f'").glyphs.size() == 2 && see("f''").f.error.empty());
    const auto over = see(R"(\sum_a^b)"), beside = see(R"(\sum_a^b)", false), forced = see(R"(\sum\limits_a^b)", false), integral = see(R"(\int_a^b)");
    CHECK(over.f.h > beside.f.h * 1.5f && forced.f.h > beside.f.h * 1.3f);
    CHECK(near(over.glyphs[1].x, over.glyphs[2].x, 20) && over.glyphs[1].x < over.f.w / 2);
    CHECK(beside.glyphs[1].x > beside.f.w / 2 && integral.glyphs[1].x > integral.glyphs[2].x + 10);
}

void spacing() {
    const auto gap = [](std::string_view tex) { const auto s = see(tex); return s.glyphs.size() < 2 ? 0 : s.glyphs[1].x - s.glyphs[0].x; };
    CHECK(gap("a+b") > gap("ab") + 20);
    CHECK(gap("-b") + 20 < gap("-") + see("a-b").glyphs[2].x - see("a-b").glyphs[1].x);   // a sign of b's own
    CHECK(near(see("x^{a+b}").glyphs[2].x - see("x^{a}").glyphs[1].x, 0.7f * gap("ab"), 6));
    CHECK(gap("a=b") > gap("a+b") && gap(R"(a\quad b)") > gap("ab") + 99);
}

void growing() {
    const float small = see("(x)").f.h, one = see(R"(\left(\frac{a}{b}\right))").f.h, two = see(R"(\left(\frac{\frac{a}{b}}{\frac{c}{d}}\right))").f.h;
    CHECK(small < one && one < two);
    const auto tall = see(R"(\left(\begin{matrix}1\\2\\3\\4\\5\\6\\7\\8\\9\end{matrix}\right))");
    CHECK(tall.glyphs.size() == 9 + 2 && tall.f.h > 900 && tall.f.svg.size() > 3000);
    CHECK(see(R"(\Bigg()").f.h > see(R"(\big()").f.h * 1.8f);
    CHECK(see(R"(\sqrt{x})").rects.size() == 1 && see(R"(\sqrt{\frac{a}{b}})").f.h > see(R"(\sqrt{x})").f.h);
    CHECK(see(R"(\begin{array}{|c|c|}\hline a&b\\\hline\end{array})").rects.size() == 5);
}

void known() {
    for (const auto* t : {R"(\begin{aligned}a&=b\\[2pt]&=c\end{aligned})", R"(\begin{cases}a&b\\c&d\end{cases})", R"(A\xrightarrow[b]{a}B)", R"(E=mc^2\tag{1})",
                          R"(\newcommand{\v}[2][x]{#1_{#2}}\v{1}\v[y]{2})", R"(\text{a $b^2$ \textbf{c}})", R"(\color{red}{x}\textcolor{#0af}{y})", R"(\sqrt[3]{x}\cancel{x}\boxed{y})",
                          R"(\hat{x}\widehat{abc}\overline{x}\underbrace{a+b}_{n}\overset{a}{b})", R"(\mathbb{R}\mathcal{A}\mathfrak{g}\mathscr{L}\boldsymbol{\beta})",
                          R"(a\equiv b\pmod{n}\not=c\notin d)", "α²+β≤∑é→∞ℝ", R"(\operatorname*{arg\,max}_x\left.\frac{a}{b}\right|_0)", R"(\$\%\#\&\_\{\})"})
        CHECK(clean(t));
}

void errors() {
    const auto f = math_figure(R"(a + \nosuch)", true, 16, "#000");
    CHECK(f.ok() && f.error.contains(R"(\nosuch)") && f.svg.contains("fill=\"#d1242f\""));
    CHECK(math_figure("日", true, 16, "#000").error.contains("日"));
    for (const auto* t : {"{a", "a}", R"(\left(a)", R"(\begin{matrix}a)", "x^", R"(\frac{a)", R"(\left(a\right?)", "x^a^b", R"(\begin{nosuch}a\end{nosuch})", R"(\color{nosuch}a)"}) {
        const auto e = math_figure(t, true, 16, "#000");
        CHECK(e.ok() && !e.error.empty());
        if (!e.ok() || e.error.empty()) std::fprintf(stderr, "  %s\n", t);
    }
}

/// Everything returns, soon, with a finite size and a bounded picture.
void anything() {
    const auto fine = [](const std::string& t, float px = 16) {
        const auto from = std::clock();
        const Figure f = math_figure(t, t.size() % 2, px, "#000");
        const double took = static_cast<double>(std::clock() - from) / CLOCKS_PER_SEC;
        const bool good = took < 2 && f.svg.size() < 12'000'000 && std::isfinite(f.w) && std::isfinite(f.h) && f.w >= 0 && f.h >= 0 && f.w < 20'000 && f.h < 20'000 &&
                          !f.svg.contains("nan") && !f.svg.contains("inf") && f.error.size() < 2000;
        if (!good) std::fprintf(stderr, "  %.2f s, %zu bytes, %g x %g: %s\n", took, f.svg.size(), static_cast<double>(f.w), static_cast<double>(f.h), t.substr(0, 200).c_str());
        return good;
    };
    const auto times = [](std::string_view s, int n) { std::string out; while (n-- > 0) out += s; return out; };
    for (const auto* s : {"{", "}", "\\frac", "\\sqrt{", "\\left(", "x^", "^", "_", "'", "\\begin{matrix}", "\\hat", "$", "\\text{$", "&", "\\\\", "\\over", "[", "\\sqrt[", "a", "\\overbrace{",
                          "\\left(\\frac{a}{", "\\begin{array}{*{99}{*{99}{c}}}", "\\hline", "\\color{red}", "\\sum_", "\\middle|", "\\right)", "\\end{x}", "\\not", "\\mathbf", "\\hspace{99999em}"})
        CHECK(fine(times(s, 20'000)));
    CHECK(fine(R"(\def\a{\a}\a)") && fine(R"(\def\a{\a\a}\a)") && fine(R"(\def\a#1{\a{#1#1}}\a{xx})") && fine(R"(\newcommand\a{x\b}\newcommand\b{\a}\a)"));
    CHECK(fine(R"(\rule{99999em}{99999em}\left(\rule{1em}{99999em}\right)\kern-99999em x)", 1000) && fine("x", 0) && fine("x", -1) && fine("x", NAN) && fine("x", INFINITY));

    static constexpr std::string_view kPieces[] = {"{", "}", "{", "}", "^", "_", "&", "\\\\", "$", "'", " ", "[", "]", "#1", "%", "\n", "\\", "~", "a", "x", "1", "+", "=", ",", "\xff", "\xe2\x88", "é", "∑", "\\frac",
        "\\sqrt", "\\left", "\\right", "\\middle", "(", ")", ".", "|", "\\begin{matrix}", "\\end{matrix}", "\\begin{array}{c|c}", "\\end{array}", "\\begin{aligned}", "\\end{aligned}",
        "\\begin{cases}", "\\end{cases}", "\\begin", "\\end", "\\hline", "\\text", "\\mathbb", "\\bf", "\\hat", "\\widehat", "\\overbrace", "\\sum", "\\int", "\\limits", "\\lim", "\\over",
        "\\def", "\\newcommand", "\\a", "\\let", "\\color", "\\textcolor", "\\boxed", "\\cancel", "\\tag", "\\not", "\\substack", "\\genfrac", "\\xrightarrow", "\\kern", "-3mu", "2em", "\\hspace",
        "\\rule", "\\raisebox", "\\dots", "\\operatorname", "\\mathchoice", "\\pmod", "\\stackrel", "\\phantom", "\\smash", "\\big", "\\Bigg", "\\displaystyle", "\\large", "\\prescript", "\\root", "\\of", "\\cfrac"};
    std::mt19937 dice(12345);
    for (int i = 0; i < 6000 && failed < 20; ++i) {
        std::string t;
        for (auto n = dice() % 40; n > 0; --n) t += kPieces[dice() % std::size(kPieces)];
        CHECK(fine(t));
    }
    const std::string whole = R"(\begin{aligned} f(x) &= \sum_{i=0}^{n} \frac{a_i}{\sqrt[3]{1+x}} \\ &= \left\{ \begin{array}{c|c} a & \text{if $x$} \\ \hline b & \mathbb{R} \end{array} \right. \tag{1} \end{aligned})";
    for (std::size_t i = 0; i <= whole.size(); ++i) CHECK(fine(whole.substr(0, i)) && fine(whole.substr(i)));
    for (int i = 0; i < 3000 && failed < 20; ++i) {
        std::string t = whole;
        for (int k = 0; k < 4; ++k) t[dice() % t.size()] = static_cast<char>(dice() % 256);
        CHECK(fine(t));
    }
}

} // namespace

int main() {
    figure();
    fractions();
    scripts();
    spacing();
    growing();
    known();
    errors();
    anything();
    if (failed) std::fprintf(stderr, "%d failed\n", failed);
    else std::puts("math: all passed");
    return failed ? 1 : 0;
}
