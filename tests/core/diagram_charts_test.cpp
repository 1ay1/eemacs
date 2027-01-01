// eemacs::core::diagram_figure for sequence diagrams, charts and trees: what
// has to be true of a drawing, read back from its SVG, not its bytes.

#include <eemacs/core/figure.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using namespace eemacs::core;

namespace {

int failed = 0;
#define CHECK(x)                                                                  \
    do {                                                                          \
        if (!(x)) ++failed, std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
    } while (0)

struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] double cx() const { return x + w / 2; }
    [[nodiscard]] double cy() const { return y + h / 2; }
    [[nodiscard]] bool meets(const Box& o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
    [[nodiscard]] bool holds(const Box& o) const { return o.x >= x && o.y >= y && o.x + o.w <= x + w && o.y + o.h <= y + h; }
};
struct Text { std::string text; Box box; };
struct Drawing { Figure fig; std::vector<Text> texts; std::vector<Box> rects; int circles = 0; };

/// Letters all as wide as each other: then a text's box is known here too.
[[nodiscard]] float wide(std::string_view s, float px, bool) {
    return static_cast<float>(std::ranges::count_if(s, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; })) * px * 0.6f;
}
[[nodiscard]] FigureStyle style(bool dark = true) {
    FigureStyle st;
    st.measure = wide;
    if (!dark) return st;
    st.ink = "#cdd6f4", st.dim = "#a6adc8", st.line = "#6c7086", st.ground = "#1e1e2e", st.fill = "#313244", st.accent = "#cba6f7";
    st.tones = {"#89b4fa", "#a6e3a1", "#f9e2af", "#f38ba8", "#cba6f7", "#f5c2e7", "#94e2d5", "#fab387"};
    return st;
}

[[nodiscard]] double attr(std::string_view tag, std::string_view name) {
    const auto at = tag.find(" " + std::string(name) + "=\"");
    return at == std::string_view::npos ? 0 : std::atof(std::string(tag.substr(at + name.size() + 3, 24)).c_str());
}
void swap_all(std::string& s, std::string_view from, std::string_view to) {
    for (std::size_t i = 0; (i = s.find(from, i)) != std::string::npos; i += to.size()) s.replace(i, from.size(), to);
}

[[nodiscard]] Drawing draw(std::string_view src, bool dark = true) {
    Drawing d{.fig = diagram_figure(src, style(dark)), .texts = {}, .rects = {}};
    const std::string_view s = d.fig.svg;
    for (std::size_t i = 0; (i = s.find('<', i)) != std::string_view::npos; ++i) {
        const auto end = std::min(s.find('>', i), s.size() - 1);
        const auto tag = s.substr(i, end - i + 1);
        if (tag.starts_with("<rect")) d.rects.push_back({attr(tag, "x"), attr(tag, "y"), attr(tag, "width"), attr(tag, "height")});
        if (tag.starts_with("<circle")) ++d.circles;
        if (!tag.starts_with("<text")) continue;
        std::string t(s.substr(end + 1, s.find("</text>", end) - end - 1));
        swap_all(t, "&lt;", "<"), swap_all(t, "&gt;", ">"), swap_all(t, "&quot;", "\""), swap_all(t, "&amp;", "&");
        const double px = attr(tag, "font-size"), w = static_cast<double>(wide(t, static_cast<float>(px), false)), x = attr(tag, "x");
        const double left = tag.find("\"middle\"") != std::string_view::npos ? x - w / 2 : tag.find("\"end\"") != std::string_view::npos ? x - w : x;
        d.texts.push_back({t, {left, attr(tag, "y") - px * 0.85, w, px}});
    }
    return d;
}

[[nodiscard]] const Box* find(const Drawing& d, std::string_view text) {
    for (const auto& t : d.texts) if (t.text == text) return &t.box;
    std::fprintf(stderr, "no text \"%.*s\"\n", static_cast<int>(text.size()), text.data());
    ++failed;
    static const Box none;
    return &none;
}
/// The smallest box drawn round a text.
[[nodiscard]] Box round(const Drawing& d, std::string_view text) {
    const Box t = *find(d, text);
    Box best{0, 0, 1e9, 1e9};
    for (const Box& r : d.rects) if (r.holds(t) && r.w * r.h < best.w * best.h) best = r;
    return best;
}

/// A number that is none, in a tag: "nan" may well be written in a text.
[[nodiscard]] bool broken(std::string_view svg) {
    for (std::size_t i = 0; (i = svg.find('<', i)) != std::string_view::npos; ++i) {
        const auto tag = svg.substr(i, svg.find('>', i) - i);
        for (const std::string_view bad : {"nan", "inf"})
            for (std::size_t at = 0; (at = tag.find(bad, at)) != std::string_view::npos; ++at)
                if (std::string_view("\" ,-(MLHVCQAmlhvcqa").contains(tag[at - 1])) return true;
    }
    return false;
}

/// No text on another, none outside of the picture, and nothing that is no number.
[[nodiscard]] bool tidy(const Drawing& d, const char* what) {
    bool good = d.fig.ok();
    const auto view = d.fig.svg.find("viewBox=\"");
    double x = 0, y = 0, w = 0, h = 0;
    if (view == std::string::npos || std::sscanf(d.fig.svg.c_str() + view, "viewBox=\"%lf %lf %lf %lf", &x, &y, &w, &h) != 4) good = false;
    for (std::size_t i = 0; i < d.texts.size(); ++i) {
        const Text& a = d.texts[i];
        if (!Box{x, y, w, h}.holds(a.box)) good = false, std::fprintf(stderr, "%s: \"%s\" is outside\n", what, a.text.c_str());
        for (std::size_t j = i + 1; j < d.texts.size(); ++j)
            if (a.box.meets(d.texts[j].box)) good = false, std::fprintf(stderr, "%s: \"%s\" is on \"%s\"\n", what, a.text.c_str(), d.texts[j].text.c_str());
    }
    if (broken(d.fig.svg)) good = false;
    return good;
}

const std::vector<std::string> kSamples{
    R"(sequenceDiagram
    title A shop
    autonumber
    box Aqua Front
    actor U as User<br/>at home
    participant W as Web
    end
    box Back
    participant A@{ "type" : "control" } as API
    participant DB@{ "type": "database" }
    end
    U->>+W: Open the page of the shop and look at everything there is
    W->>+A: GET /things
    loop until it answers
        A-)DB: select * from things where price < 100
        DB--)A: rows
        alt nothing found
            A--xW: 404
        else some
            A-->>-W: 200 with a very long answer that goes on and on
        end
    end
    Note over W,A: They talk<br/>a lot
    Note left of U: Waits
    Note right of DB: Sleeps again
    W->>W: render
    create participant L as Log
    W->>L: remember
    destroy L
    L-xW: gone
    par one
        W->>A: this
    and two
        W->>DB: that
    end
    rect rgba(0, 0, 255, 0.2)
    critical save
        A<<->>DB: both ways
    option no room
        A<<-->>DB: and dashed
    end
    end
    opt maybe
        A-xDB: lost
    end
    break when it fails
        A->U: line
    end
    W-->-U: dashed line
)",
    R"(pie showData title Pets & "friends"
    "Dogs" : 386
    "Cats <b>" : 85.5
    "Rats" : 15
    "Bees" : 0
)",
    R"(gantt
    title Plan
    dateFormat YYYY-MM-DD
    excludes weekends
    section First
    Design       :done, d1, 2024-01-01, 3d
    Build it all :active, b1, after d1, 5d
    Check        :crit, c1, after b1, 2d
    section Second
    Write        :w1, 2024-01-03, 1w
    Wait         :until c1
    Out          :milestone, after c1, 0d
    Now          :vert, 2024-01-05, 0d
)",
    R"x(xychart-beta
    title "Sales"
    x-axis "Month" [jan, feb, "mar ch", apr]
    y-axis "Money (in $)" 4000 --> 11000
    bar "b" [5000, 6000, 7500, 8200]
    line "l" [5000, 6500, 7000 "here", 10900]
)x",
    R"(xychart horizontal
    x-axis 0 --> 10
    bar [1, -2.5, 3]
    line [+1.3, .6, -.34]
)",
    R"(quadrantChart
    title Reach
    x-axis Low Reach --> High Reach
    y-axis Low Engagement --> High Engagement
    quadrant-1 We should expand
    quadrant-2 Need to promote
    quadrant-3 Re-evaluate
    quadrant-4 May be improved
    Campaign A: [0.3, 0.6]
    Campaign B:::hot: [0.32, 0.61] radius: 9
    Campaign C: [0.99, 0.02] color: #ff3300
    classDef hot color: #109060
)",
    R"(packet-beta
    title TCP
    0-15: "Source Port"
    16-31: "Destination Port"
    32-63: "Sequence Number"
    64-105: "Across a row"
    106: "URG"
    107: "ACK"
    +20: "Window"
)",
    R"(mindmap
  root((mind<br/>map))
    Origins
      Long history
      ::icon(fa fa-book)
      Popularisation
        British popular psychology author Tony Buzan
    Research[On effectiveness]
      id1["`**two**
lines`"]
      Uses(Round)
        Creative techniques))Bang((
    Tools{{Hex}}
      e)Cloud(
      Mermaid
)",
    R"(timeline
    title History of Social Media Platform
    section Early
    2002 : LinkedIn
    2004 : Facebook : Google
    section Later<br>on
    2005 : YouTube
         : and something long that has to be wrapped
    2006 : Twitter
)",
    R"(gitGraph
    commit id: "one"
    commit
    branch develop order: 2
    checkout develop
    commit id: "a longer message" tag: "v1"
    commit type: HIGHLIGHT
    checkout main
    commit id: "pick me" type: REVERSE tag: "x" tag: "y"
    merge develop id: "joined" tag: "v2"
    branch side order: 1
    commit
    switch develop
    cherry-pick id: "pick me"
    merge side
)",
    R"(journey
    title My working day
    section Go to work
      Make tea: 5: Me
      Go upstairs: 3: Me, Cat
      Do work: 1: Me, Cat, Dog
    section Go home
      Sit down: 0: Me
)",
    R"(kanban
  Todo
    [Create Documentation]
    docs[Create Blog about the new diagram]
  id9[Ready for deploy]
    id8[Design grammar]@{ assigned: 'knsv' }
    id4[Create parsing tests]@{ ticket: MC-2038, assigned: 'K.Sveidqvist', priority: 'High' }
  Done
)"};

void samples() {
    for (const auto& s : kSamples)
        for (const bool dark : {true, false}) {
            const Drawing d = draw(s, dark);
            CHECK(tidy(d, s.substr(0, 12).c_str()));
            if (!d.fig.error.empty()) ++failed, std::fprintf(stderr, "%s: %s\n", s.substr(0, 12).c_str(), d.fig.error.c_str());
        }
}

void sequence() {
    std::string src = "sequenceDiagram\n";
    for (int i = 0; i < 20; ++i) src += std::string(i % 3 ? "A->>B" : "B-->>C") + ": message " + std::to_string(i) + "\n";
    Drawing d = draw(src);
    for (int i = 1; i < 20; ++i) CHECK(find(d, "message " + std::to_string(i))->y > find(d, "message " + std::to_string(i - 1))->y);
    // in the order they are first named
    CHECK(find(d, "B")->x < find(d, "C")->x && find(d, "C")->x < find(d, "A")->x);
    // tall: the actors stand at the bottom as well
    CHECK(std::ranges::count(d.texts, "A", &Text::text) == 2);
    CHECK(std::ranges::count(draw("sequenceDiagram\nA->>B: hi").texts, "A", &Text::text) == 1);

    // a long text pushes the lifelines apart, and stands between them
    d = draw("sequenceDiagram\nparticipant A\nparticipant B\nA->>B: this one is quite long as messages go\nB->>B: to myself\nNote right of A: a note");
    const Box said = *find(d, "this one is quite long as messages go");
    CHECK(find(d, "A")->cx() < said.x && find(d, "B")->cx() > said.x + said.w);
    CHECK(find(d, "to myself")->x > find(d, "B")->cx());
    CHECK(round(d, "a note").x > find(d, "A")->cx() && round(d, "a note").w < 200);

    // names with dashes, aliases, numbers from where they are told to start
    d = draw("sequenceDiagram\nautonumber 10 5\nparticipant my-xbox as Box\nmy-xbox->>tv-set: on\ntv-set-->>my-xbox: ok");
    CHECK(d.fig.error.empty());
    (void)find(d, "Box"), (void)find(d, "tv-set"), (void)find(d, "10"), (void)find(d, "15");

    // frames stand round what is in them, and round each other
    d = draw("sequenceDiagram\nA->>B: before\nloop outer\nA->>B: first\nalt inner\nA->>B: second\nelse other\nA->>B: third\nend\nend\nA->>B: after");
    CHECK(tidy(d, "frames"));
    CHECK(find(d, "loop")->y > find(d, "before")->y && find(d, "alt")->y > find(d, "first")->y && find(d, "after")->y > find(d, "third")->y);
    CHECK(find(d, "alt")->x > find(d, "loop")->x);

    // one bad line is named, and the rest is there
    d = draw("sequenceDiagram\nA->>B: one\nthis is nothing\nB->>A: two");
    CHECK(d.fig.ok() && d.fig.error.find("Line 3") != std::string::npos);
    (void)find(d, "two");
    d = draw("sequenceDiagram\nloop forever\nA->>B: one");
    CHECK(d.fig.ok() && d.fig.error.find("Line 2") != std::string::npos);
    CHECK(!draw("sequenceDiagram").fig.ok() && !draw("sequenceDiagram").fig.error.empty());
}

void charts() {
    // the shares add up
    Drawing d = draw("pie\n\"a\" : 1\n\"b\" : 2\n\"c\" : 4\n\"d\" : 0.5");
    double sum = 0;
    for (const auto& t : d.texts) if (t.text.ends_with('%') && t.text.contains('.')) sum += std::atof(t.text.c_str());
    CHECK(std::abs(sum - 100) < 0.3);
    CHECK(!draw("pie").fig.ok() && !draw("pie\n\"a\" : 0").fig.ok() && !draw("pie\n\"a\" : -3").fig.ok());

    // a bar twice as high is twice as high
    d = draw("xychart-beta\nx-axis [a, b, c]\nbar [10, 20, 40]");
    std::vector<double> ticks;
    for (const auto& t : d.texts) if (t.text.front() >= '0' && t.text.front() <= '9') ticks.push_back(t.box.cy());
    CHECK(ticks.size() >= 4 && ticks.size() <= 10);
    for (std::size_t i = 2; i < ticks.size(); ++i) CHECK(std::abs((ticks[i] - ticks[i - 1]) - (ticks[1] - ticks[0])) < 0.05);
    CHECK(find(d, "a")->cx() < find(d, "b")->cx() && std::abs((find(d, "b")->cx() - find(d, "a")->cx()) - (find(d, "c")->cx() - find(d, "b")->cx())) < 0.05);

    // quadrants: 1 is top right; a dot's name is beside it
    d = draw("quadrantChart\nquadrant-1 One\nquadrant-2 Two\nquadrant-3 Three\nquadrant-4 Four\nP: [0.9, 0.9]\nQ: [0.1, 0.1]");
    CHECK(find(d, "One")->cx() > find(d, "Two")->cx() && find(d, "Three")->cy() > find(d, "Two")->cy() && find(d, "Four")->cx() > find(d, "Three")->cx());
    CHECK(find(d, "P")->cx() > find(d, "Q")->cx() && find(d, "P")->cy() < find(d, "Q")->cy());

    // a packet's fields are as wide as their bits
    d = draw("packet-beta\n0-7: \"eight\"\n8-23: \"sixteen\"\n24-31: \"last\"\n32-63: \"row\"");
    const Box eight = round(d, "eight"), sixteen = round(d, "sixteen"), row = round(d, "row");
    CHECK(std::abs((sixteen.w + 2) - 2 * (eight.w + 2)) < 0.1 && std::abs((row.w + 2) - 4 * (eight.w + 2)) < 0.1 && row.y > eight.y);
    CHECK(draw("packet-beta\n0-7: \"a\"\n4-9: \"b\"").fig.error.contains("Line 3"));
}

void gantt() {
    // four days, then eight, then days off in between
    Drawing d = draw("gantt\ndateFormat YYYY-MM-DD\nsection S\none :a, 2024-01-01, 4d\ntwo :b, after a, 8d\nthree :2024-01-05, 2024-01-09\nfour :c, 2024-01-01, until b");
    const Box one = round(d, "one"), two = round(d, "two"), three = round(d, "three"), four = round(d, "four");
    const double day = one.w / 4;
    CHECK(std::abs(two.x - (one.x + 4 * day)) < 0.1 && std::abs(two.w - 8 * day) < 0.1);
    CHECK(std::abs(three.x - two.x) < 0.1 && std::abs(three.w - 4 * day) < 0.1);
    CHECK(std::abs(four.w - one.w) < 0.1 && two.y > one.y && three.y > two.y);
    // the axis says the same: its dates are as far apart as they are
    CHECK(std::abs(find(d, "Jan 3")->cx() - (one.x + 2 * day)) < 0.1 && std::abs(find(d, "Jan 9")->cx() - (one.x + 8 * day)) < 0.1);

    // Friday and two days of work: over on Tuesday, with the weekend in between
    d = draw("gantt\ndateFormat YYYY-MM-DD\nexcludes weekends\nfirst :a, 2024-01-05, 2d\nnext :b, after a, 6d\nwhole :2024-01-05, 2024-01-09");
    CHECK(std::abs(round(d, "first").w - round(d, "whole").w) < 0.1);
    CHECK(std::abs(round(d, "next").x - (round(d, "whole").x + round(d, "whole").w)) < 0.1);

    // other formats, and what follows something further down
    d = draw("gantt\ndateFormat DD.MM.YYYY HH:mm\naxisFormat %H:%M\nlate :b, after a, 60m\nearly :a, 29.02.2024 22:00, 2h");
    CHECK(d.fig.error.empty() && std::abs(round(d, "early").w - 2 * round(d, "late").w) < 0.1 && round(d, "late").x > round(d, "early").x);
    (void)find(d, "23:00"), (void)find(d, "00:00");
    // tasks that wait for each other
    d = draw("gantt\na :a, after b, 1d\nb :b, after a, 1d");
    CHECK(!d.fig.ok() && !d.fig.error.empty());
    CHECK(!draw("gantt\nsection x").fig.ok());
    CHECK(draw("gantt\nx :2024-02-31, 3d\ny :2024-02-01, 3d").fig.error.contains("Line 2"));
}

void trees() {
    Drawing d = draw("mindmap\n  root\n    A\n      A1\n      A2\n    B\n      B1\n    C\n    D");
    CHECK(tidy(d, "mindmap"));
    const double root = find(d, "root")->cx();
    // both sides are used, and children stand further out than their parents
    CHECK(find(d, "A")->cx() > root && find(d, "D")->cx() < root && find(d, "A1")->cx() > find(d, "A")->cx());
    CHECK(find(d, "A1")->cy() < find(d, "A2")->cy());

    d = draw("timeline\n2002 : x\n2004 : y : z\n     : w");
    CHECK(find(d, "2002")->cx() < find(d, "2004")->cx() && find(d, "y")->cy() < find(d, "z")->cy() && find(d, "z")->cy() < find(d, "w")->cy());
    CHECK(std::abs(find(d, "y")->cx() - find(d, "2004")->cx()) < 0.1);

    d = draw("gitGraph\ncommit id: \"a\"\nbranch dev\ncommit id: \"b\"\ncheckout main\ncommit id: \"c\"\nmerge dev id: \"m\"");
    CHECK(find(d, "a")->cx() < find(d, "b")->cx() && find(d, "b")->cx() < find(d, "c")->cx() && find(d, "c")->cx() < find(d, "m")->cx());
    CHECK(find(d, "b")->cy() > find(d, "a")->cy() && std::abs(find(d, "m")->cy() - find(d, "a")->cy()) < 0.1);
    CHECK(find(d, "dev")->cy() > find(d, "main")->cy());
    d = draw("gitGraph TB:\ncommit id: \"a\"\ncommit id: \"b\"");
    CHECK(find(d, "a")->cy() < find(d, "b")->cy());
    CHECK(draw("gitGraph\ncommit\nmerge nowhere").fig.error.contains("Line 3"));

    d = draw("journey\nsection S\nBad: 1: Me\nGood: 5: Me");
    CHECK(d.fig.ok() && find(d, "Bad")->cx() < find(d, "Good")->cx());

    d = draw("kanban\n  A\n    [one]\n    [two]\n  B\n    [three]");
    CHECK(find(d, "one")->cy() < find(d, "two")->cy() && find(d, "three")->cx() > find(d, "one")->cx() && std::abs(find(d, "three")->cy() - find(d, "one")->cy()) < 0.1);
}

/// Whatever is written in a diagram is text in its picture, never markup.
void escaped() {
    const std::string evil = "<script>&\"x\"";
    for (const std::string& s : {"sequenceDiagram\nA->>B: " + evil, "pie\n'" + evil + "' : 3", "gantt\n" + evil + " :2024-01-01, 3d", "mindmap\n  " + evil, "timeline\n" + evil + " : " + evil,
                                 "gitGraph\ncommit id: '" + evil + "'", "journey\n" + evil + ": 3: " + evil, "kanban\n  " + evil + "\n    " + evil, "quadrantChart\nquadrant-1 " + evil}) {
        const Figure f = diagram_figure(s, style());
        CHECK(f.ok() && !f.svg.contains("<script") && f.svg.contains("&lt;script&gt;"));
    }
}

using Clock = std::chrono::steady_clock;
[[nodiscard]] double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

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

/// A text is typed letter by letter: each of its beginnings is drawn, soon, or says why not.
void typed() {
    double worst = 0;
    for (const auto& s : kSamples)
        for (std::size_t n = 0; n <= s.size(); ++n) {
            const auto t0 = Clock::now();
            const Figure f = diagram_figure(std::string_view(s).substr(0, n), style());
            worst = std::max(worst, ms_since(t0));
            if (!f.ok() && f.error.empty()) ++failed, std::fprintf(stderr, "no picture and no reason: %s\n", s.substr(0, n).c_str());
            if (broken(f.svg)) ++failed, std::fprintf(stderr, "no number: %s\n", s.substr(0, n).c_str());
            if (!fits(s.substr(0, n))) ++failed, std::fprintf(stderr, "too wide in letters: %s\n", s.substr(0, n).c_str());
        }
    CHECK(worst < 500);
    std::printf("typed: the slowest took %.1f ms\n", worst);
}

void garbage() {
    std::mt19937 dice(7);
    const auto roll = [&](std::size_t n) { return static_cast<std::size_t>(dice() % std::max<std::size_t>(n, 1)); };
    const std::vector<std::string> bits{":", ";", "[", "]", "((", "))", "{", "}", "-->", "->>", "-x", "\"", "`", ",", "end", "\n", "\n\n", "    ", "@{", "99999999999", "-1", "1e300", "nan", "0", "after a", "until b",
                                        "\xff\xfe", "\xe2\x82", "é", "日本", "<br/>", "&#0;", "#35;", "<b>", "section ", "loop ", "else", "alt x", "box red", "%Y", "::", "+", "-", "merge ", "branch ", "()", "title ", "|"};
    double worst = 0;
    for (int i = 0; i < 6000; ++i) {
        std::string s = kSamples[roll(kSamples.size())];
        const auto head = s.find('\n');
        for (std::size_t n = 1 + roll(12); n > 0; --n) {
            const std::size_t at = head + roll(s.size() - head);
            switch (roll(4)) {
                case 0: s.insert(at, bits[roll(bits.size())]); break;
                case 1: s.erase(at, roll(30)); break;
                case 2: s[at] = static_cast<char>(dice()); break;
                default: s.insert(at, s.substr(head + roll(s.size() - head), roll(60)));
            }
        }
        const auto t0 = Clock::now();
        const Figure f = diagram_figure(s, style(i % 2 == 0));
        worst = std::max(worst, ms_since(t0));
        CHECK(f.ok() || !f.error.empty());
        CHECK(std::isfinite(f.w) && std::isfinite(f.h) && !broken(f.svg));
        CHECK(fits(s));
        if (failed > 20) return;
    }
    CHECK(worst < 1000);
    std::printf("garbage: the slowest took %.1f ms\n", worst);
}

/// Long ones: drawn or refused, not waited for.
void large() {
    struct Many { const char* name; std::string head; std::string (*line)(int); int n; };
    for (const Many& m : {Many{"sequence", "sequenceDiagram\n", [](int i) { return "A" + std::to_string(i % 60) + "->>A" + std::to_string(i * 7 % 60) + ": message " + std::to_string(i) + "\n"; }, 2000},
                          Many{"nested", "sequenceDiagram\nA->>B: x\n", [](int) { return std::string("loop again\n"); }, 2000},
                          Many{"pie", "pie\n", [](int i) { return "\"s" + std::to_string(i) + "\" : " + std::to_string(i + 1) + "\n"; }, 190},
                          Many{"gantt", "gantt\nexcludes weekends\nt :2024-01-01, 3d\n", [](int i) { return "t" + std::to_string(i) + " :x" + std::to_string(i) + ", after x" + std::to_string(i + 1) + ", 9d\n"; }, 1400},
                          Many{"mindmap", "mindmap\n root\n", [](int i) { return std::string(static_cast<std::size_t>(2 + i % 7), ' ') + "leaf " + std::to_string(i) + "\n"; }, 1400},
                          Many{"deep", "mindmap\n root\n", [](int i) { return std::string(static_cast<std::size_t>(2 + i), ' ') + "l\n"; }, 700},
                          Many{"git", "gitGraph\ncommit\n", [](int i) { return "branch b" + std::to_string(i) + "\ncommit\ncheckout main\nmerge b" + std::to_string(i) + "\n"; }, 190},
                          Many{"timeline", "timeline\n", [](int i) { return std::to_string(i) + " : event\n"; }, 700},
                          Many{"journey", "journey\n", [](int i) { return "step " + std::to_string(i) + ": 3: me\n"; }, 1400},
                          Many{"kanban", "kanban\n A\n", [](int i) { return "  [card " + std::to_string(i) + "]\n"; }, 1400},
                          Many{"packet", "packet-beta\n", [](int) { return std::string("+9: \"field\"\n"); }, 1400}}) {
        std::string s = m.head;
        for (int i = 0; i < m.n; ++i) s += m.line(i);
        const auto t0 = Clock::now();
        const Figure f = diagram_figure(s, style());
        const double ms = ms_since(t0);
        std::printf("large %-9s %6.1f ms  %.0fx%.0f %s\n", m.name, ms, static_cast<double>(f.w), static_cast<double>(f.h), f.error.c_str());
        CHECK(ms < 1500 && (f.ok() || !f.error.empty()));
    }
}

} // namespace

int main() {
    samples();
    sequence();
    charts();
    gantt();
    trees();
    escaped();
    typed();
    garbage();
    large();
    if (failed == 0) std::puts("diagram charts: ok");
    return failed ? 1 : 0;
}
