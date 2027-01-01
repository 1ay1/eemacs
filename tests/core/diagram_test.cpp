// eemacs::core's diagrams. What must hold of every drawing, whatever the exact
// places are: boxes apart, ranks going the way asked for, text escaped, and an
// answer, quickly, for whatever is there while one is typed.

#include <eemacs/core/figure.hpp>

#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using eemacs::core::diagram_figure;
using eemacs::core::Figure;
using eemacs::core::FigureStyle;

namespace {

int failed = 0;
#define CHECK(x)                                                                  \
    do {                                                                          \
        if (!(x)) ++failed, std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
    } while (0)

const FigureStyle style;

constexpr std::string_view kFlow = R"(flowchart TD
    A[Start] --> B{Is it "ok"?}
    B -->|yes| C(Go on)
    B -- no --> D[[Stop]]
    subgraph one [The first]
        direction LR
        C --> E[(Store)]
        E -.-> F((x))
    end
    F ==> A
    classDef hot fill:#f96,stroke:#333,stroke-width:3px
    class D hot
)";
constexpr std::string_view kState = R"(stateDiagram-v2
    [*] --> Idle
    Idle --> Work : go
    state Work {
        [*] --> Read
        Read --> Write
        --
        [*] --> Beat
    }
    state pick <<choice>>
    Work --> pick
    pick --> Idle : again
    pick --> [*]
    note right of Idle
        waits
    end note
    note left of Work : busy
)";
constexpr std::string_view kClass = R"(classDiagram
    direction TB
    namespace Zoo {
        class Animal~T~ {
            <<interface>>
            +int age
            -List~Map~String, int~~ names
            +mate(Animal other)* bool
            #count()$
        }
        class Duck
    }
    Animal <|-- Duck : is a
    Duck "1" *-- "0..*" Egg : lays
    Egg ..> Nest
    note for Duck "can swim"
    note "on its own"
)";
constexpr std::string_view kEr = R"(erDiagram
    CUSTOMER ||--o{ ORDER : places
    CUSTOMER {
        string name PK "never empty"
        int age
    }
    ORDER ||--|{ LINE-ITEM : contains
    CUSTOMER }|..|{ ADDRESS : uses
    p[Person] one or more optionally to zero or one CUSTOMER : "may be"
)";

struct Rect { double x = 0, y = 0, w = 0, h = 0; };

[[nodiscard]] double value(std::string_view tag, std::string_view name) {
    const auto at = tag.find(" " + std::string(name) + "=\"");
    return at == std::string_view::npos ? 0 : std::strtod(std::string(tag.substr(at + name.size() + 3, 24)).c_str(), nullptr);
}

/// The boxes drawn in the plain colours of a node.
[[nodiscard]] std::vector<Rect> boxes(const std::string& svg) {
    std::vector<Rect> out;
    for (auto i = svg.find("<rect"); i != std::string::npos; i = svg.find("<rect", i + 1)) {
        const auto tag = std::string_view(svg).substr(i, svg.find('>', i) - i);
        if (tag.contains("fill=\"" + style.fill + "\"") && tag.contains("stroke=\"" + style.line + "\"")) out.push_back({value(tag, "x"), value(tag, "y"), value(tag, "width"), value(tag, "height")});
    }
    return out;
}

/// Where a text stands; -1, -1 when it is not there.
[[nodiscard]] Rect place(const std::string& svg, std::string_view text) {
    const auto at = svg.find(">" + std::string(text) + "</text>");
    if (at == std::string::npos) return {-1, -1};
    const auto from = svg.rfind("<text", at);
    const auto tag = std::string_view(svg).substr(from, at - from);
    return {value(tag, "x"), value(tag, "y")};
}

[[nodiscard]] bool apart(const std::vector<Rect>& all) {
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t k = i + 1; k < all.size(); ++k)
            if (all[i].x < all[k].x + all[k].w && all[k].x < all[i].x + all[i].w && all[i].y < all[k].y + all[k].h && all[k].y < all[i].y + all[i].h) return false;
    return true;
}

/// In letters too: as wide as was asked for at most, a line a row. (How many cells a letter has is counted as its own.)
[[nodiscard]] bool fits(std::string_view text) {
    for (const int width : {20, 47, 110}) {
        const auto l = eemacs::core::diagram_letters(text, width);
        if (l.w > width) return false;
        for (const auto& row : l.rows) {
            int w = 0;
            for (const auto& p : row) {
                if (p.text.contains('\n')) return false;
                for (const char c : p.text) w += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
            }
            if (w > width) return false;
        }
    }
    return true;
}

/// Something to show, or a reason why not.
[[nodiscard]] bool answers(std::string_view text) {
    const Figure f = diagram_figure(text, style);
    if (!fits(text)) return false;
    return f.ok() ? f.w > 0 && f.h > 0 && f.svg.ends_with("</svg>\n") && !f.svg.contains("nan") && !f.svg.contains("inf\"") : !f.error.empty();
}

[[nodiscard]] double ms_since(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }

void samples() {
    for (const auto s : {kFlow, kState, kClass, kEr}) {
        const Figure f = diagram_figure(s, style);
        CHECK(f.ok());
        CHECK(f.error.empty());
        if (!f.error.empty()) std::fprintf(stderr, "  %s\n", f.error.c_str());
        CHECK(apart(boxes(f.svg)));
        CHECK(!boxes(f.svg).empty());
    }
    const auto state = diagram_figure(kState, style).svg;
    CHECK(place(state, "waits").x > place(state, "Idle").x);
    const auto cls = diagram_figure(kClass, style).svg;
    CHECK(cls.contains(">Animal&lt;T&gt;<") && cls.contains("«interface»") && cls.contains("List&lt;Map&lt;String, int&gt;&gt; names"));
    CHECK(cls.contains(">mate(Animal other): bool<") && cls.contains(">0..*<") && cls.contains(">can swim<") && cls.contains(">Zoo<"));
    const auto er = diagram_figure(kEr, style).svg;
    CHECK(er.contains(">LINE-ITEM<") && er.contains(">PK<") && er.contains(">never empty<") && er.contains(">Person<") && er.contains(">may be<"));
}

void subgraphs() {
    const auto svg = diagram_figure("flowchart TD\nout1 --> in1\nsubgraph g [Title]\nin1 --> in2\nend\nin2 --> out2\nout1 --> out3 --> out2\n", style).svg;
    const auto at = svg.find("rx=\"8\"");       // a group's corners
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    const auto from = svg.rfind("<rect", at);
    const auto tag = std::string_view(svg).substr(from, svg.find('>', from) - from);
    const Rect g{value(tag, "x"), value(tag, "y"), value(tag, "width"), value(tag, "height")};
    const auto holds = [&](std::string_view name) { const Rect p = place(svg, name); return p.x > g.x && p.x < g.x + g.w && p.y > g.y && p.y < g.y + g.h; };
    CHECK(holds("in1") && holds("in2") && holds("Title"));
    CHECK(!holds("out1") && !holds("out2") && !holds("out3"));
}

void directions() {
    struct Way { std::string_view name; int dx, dy; };
    struct Kind { std::string_view head, line, join; };
    for (const Way w : {Way{"TB", 0, 1}, Way{"BT", 0, -1}, Way{"LR", 1, 0}, Way{"RL", -1, 0}})
        for (const Kind k : {Kind{"flowchart ", "", " --> "}, Kind{"stateDiagram-v2\ndirection ", "", " --> "}, Kind{"classDiagram\ndirection ", "", " --> "}, Kind{"erDiagram\ndirection ", " : x", " ||--o{ "}}) {
            const std::string j(k.join), e(k.line);
            const Figure f = diagram_figure(std::string(k.head) + std::string(w.name) + "\naa" + j + "bb" + e + "\nbb" + j + "cc" + e + "\n", style);
            const Rect a = place(f.svg, "aa"), b = place(f.svg, "bb"), c = place(f.svg, "cc");
            const auto goes = [&](const Rect& p, const Rect& q) { return w.dx ? (q.x - p.x) * w.dx > 20 : (q.y - p.y) * w.dy > 20; };
            CHECK(f.ok() && goes(a, b) && goes(b, c));
        }
}

void escaping() {
    for (const std::string_view s : {"flowchart TD\nA[\"<script>x</script> & 'y'\"] -->|\"<q>\"| B", "stateDiagram-v2\nA --> B : <script> & x", "classDiagram\nA --> B : <script> & x", "erDiagram\nA ||--|| B : \"<script> & x\""}) {
        const Figure f = diagram_figure(s, style);
        CHECK(f.ok());
        CHECK(!f.svg.contains("<script") && f.svg.contains("&lt;script&gt;") && f.svg.contains("&amp;"));
    }
    // a colour is written into an attribute
    const Figure f = diagram_figure("flowchart TD\nA --> B\nstyle A fill:\"/><script>,stroke:red", style);
    CHECK(!f.svg.contains("<script"));
}

void typing() {
    for (const auto s : {kFlow, kState, kClass, kEr}) {
        const auto t = std::chrono::steady_clock::now();
        bool all = true;
        for (std::size_t n = 0; n <= s.size() && all; ++n) all = answers(s.substr(0, n));
        CHECK(all);
        CHECK(ms_since(t) < 10'000);
    }
}

void garbage() {
    std::mt19937 rng(7);
    constexpr std::string_view kBits[] = {"-->", "--", "..", "{", "}", "[", "]", "(", ")", "\"", ":", ":::", "[*]", "<<", ">>", "<<choice>>", "~", "|", "||--o{", "state ", "class ", "note ", "note right of ", "end note", "end",
                                         "subgraph ", "namespace ", "direction ", "LR", "A", "B", "Cc", " ", " ", "\n", "\n", "\n", "%%", ";", "as", "style ", "classDef ", "fill:#f", "#", "&", "`", "@{", "\xff", "é", "$", "*", "1", "to "};
    constexpr std::string_view kHeads[] = {"flowchart TD\n", "stateDiagram-v2\n", "classDiagram\n", "erDiagram\n"};
    for (int i = 0; i < 1600; ++i) {
        std::string s(kHeads[i % 4]);
        for (auto n = rng() % 70; n > 0; --n) {
            if (rng() % 12 == 0) s += static_cast<char>(rng() % 256);
            else s += kBits[rng() % std::size(kBits)];
        }
        const bool answered = answers(s);
        CHECK(answered);
        if (!answered) { std::fprintf(stderr, "%s\n", s.c_str()); break; }
    }
}

void large() {
    std::string s = "flowchart TD\n";
    for (int i = 1; i < 200; ++i) {
        s += "n" + std::to_string((i - 1) / 2) + " --> n" + std::to_string(i) + "\n";
        if (i % 7 == 0) s += "n" + std::to_string(i / 3) + " --> n" + std::to_string(i) + "\n";
    }
    double best = 1e9;   // the best of some: other programs run too
    Figure f;
    for (int i = 0; i < 8; ++i) {
        const auto t = std::chrono::steady_clock::now();
        f = diagram_figure(s, style);
        best = std::min(best, ms_since(t));
    }
    CHECK(f.ok() && boxes(f.svg).size() == 200 && apart(boxes(f.svg)));
    std::printf("200 boxes: %.1f ms\n", best);
#if defined(NDEBUG) || defined(__OPTIMIZE__)
    CHECK(best < 50);
#endif
    // far too many: said, not tried
    std::string many = "stateDiagram-v2\n";
    for (int i = 0; i < 5000; ++i) many += "a" + std::to_string(i) + " --> b" + std::to_string(i) + "\n";
    CHECK(!diagram_figure(many, style).ok() && diagram_figure(many, style).error.contains("too large"));
}

[[nodiscard]] std::string in_letters(std::string_view s, int width) {
    std::string out;
    for (const auto& row : eemacs::core::diagram_letters(s, width).rows) {
        for (const auto& p : row) out += p.text;
        out += '\n';
    }
    return out;
}

void letters() {
    const auto same = [](std::string_view what, int width, std::string_view want) {
        const auto got = in_letters(what, width);
        CHECK(got == want);
        if (got != want) std::fprintf(stderr, "%s\nnot\n%s\n", got.c_str(), std::string(want).c_str());
    };
    same("flowchart LR\nA[One] --> B(Two)", 60, R"(┌─────┐      ╭─────╮
│ One ├─────▶│ Two │
└─────┘      ╰─────╯
)");
    // too wide to go across: it goes down
    same("flowchart LR\nA[One] -->|so| B{Two}", 14, R"(┌─────┐
│ One │
└──┬──┘
   │
   │
  so
   ▼
╱─────╲
│ Two │
╲─────╱
)");
    same("sequenceDiagram\nA->>+B: Hi\nB-->>-A: Yes\nloop often\nA->>A: hm\nend", 60, R"(╭───╮    ╭───╮
│ A │    │ B │
╰─┬─╯    ╰─┬─╯
  │   Hi   │
  ├───────▶┃
  │   Yes  ┃
  │◀╌╌╌╌╌╌╌┫
╭─ loop often ──╮
│ ├──╮ hm  │    │
│ │◀─╯     │    │
╰───────────────╯
)");
    // every box and every text of the samples is there
    const auto flow = in_letters(kFlow, 100), state = in_letters(kState, 100), cls = in_letters(kClass, 120), er = in_letters(kEr, 120);
    for (const std::string_view w : {"Start", "Is it \"ok\"?", "yes", "no", "Go on", "Stop", "The first", "Store"}) CHECK(flow.contains(w));
    for (const std::string_view w : {"Idle", "Work", "Read", "Write", "Beat", "again", "waits", "busy", "◉"}) CHECK(state.contains(w));
    for (const std::string_view w : {"Animal<T>", "«interface»", "0..*", "can swim", "Zoo", "△"}) CHECK(cls.contains(w));
    for (const std::string_view w : {"LINE-ITEM", "PK", "never empty", "Person", "may be", "1..*"}) CHECK(er.contains(w));
    CHECK(in_letters("nonsense\nA --> B", 80).empty() && in_letters("flowchart TD\nA[A long name for a small room] --> B", 8).empty());
    // many boxes: soon, or not at all
    std::string s = "flowchart TD\n";
    for (int i = 1; i < 140; ++i) s += "n" + std::to_string((i * 7) % 60) + " --> n" + std::to_string((i * 13) % 90) + "\n";
    const auto t = std::chrono::steady_clock::now();
    (void)in_letters(s, 200);
    std::printf("a tangle in letters: %.1f ms\n", ms_since(t));
}

void unknown() {
    for (const std::string_view s : {"", "  \n\n", "nonsense\nA --> B", "%% only a comment", "---\ntitle: x\n---\n"}) {
        const Figure f = diagram_figure(s, style);
        CHECK(!f.ok() && f.error.contains(' '));
    }
    CHECK(diagram_figure("nonsense\nA --> B", style).error.contains("nonsense"));
    for (const std::string_view s : {"stateDiagram-v2", "classDiagram", "erDiagram", "flowchart TD"}) CHECK(!diagram_figure(s, style).error.empty());
}

} // namespace

int main() {
    samples();
    subgraphs();
    directions();
    escaping();
    typing();
    garbage();
    large();
    letters();
    unknown();
    if (failed == 0) std::puts("diagram: ok");
    return failed ? 1 : 0;
}
