// eemacs-tui-tests — the TUI's logic, without a terminal.
//
// Pointer is fed synthetic SGR reports and a fake resolver; the window tree
// algebra and hit-target codec are exercised directly; and the whole frame
// is rendered headlessly to check hit regions land where the pixels are.

#include <cstdio>
#include <algorithm>
#include <string>

#include <maya/core/hit.hpp>
#include <maya/dsl.hpp>
#include <maya/print.hpp>

#include <eemacs/tui/tui.hpp>

#include "demo/reduce.hpp"

#include <eemacs/core/layout.hpp>
#include <eemacs/core/tabs.hpp>

using namespace eemacs::tui;

namespace {

int g_failed = 0, g_passed = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (cond) ++g_passed;                                                       \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

maya::MouseEvent ev(maya::MouseButton b, maya::MouseEventKind k, int x, int y, bool shift = false) {
    return {b, k, maya::Columns{x + 1}, maya::Rows{y + 1}, {.shift = shift}};   // SGR is 1-based
}

/// Fake layout: a TextArea at x ∈ [0,40), a Divider at x == 40, a ScrollBar at x ≥ 41.
std::optional<Hit> fake(Cell c) {
    if (c.x < 40) return Hit{target::TextArea{WindowId{1}}, c, {40, 20}};
    if (c.x == 40) return Hit{target::Divider{SplitId{1}, 0, Axis::row}, {0, c.y}, {1, 20}};
    return Hit{target::ScrollBar{WindowId{1}}, {0, c.y}, {1, 20}};
}

void test_click_and_multiclick() {
    std::printf("pointer: click / double / triple\n");
    Pointer p;
    auto t0 = Clock::now();
    using MB = maya::MouseButton;
    using MK = maya::MouseEventKind;

    auto g = p.feed(ev(MB::Left, MK::Press, 5, 3), t0, Resolver{fake});
    CHECK(g.size() == 1);
    const auto* pr = std::get_if<gesture::Press>(&g[0]);
    CHECK(pr && pr->count == 1 && pr->at.local == (Cell{5, 3}));

    g = p.feed(ev(MB::Left, MK::Release, 5, 3), t0, Resolver{fake});
    CHECK(!g.empty() && std::holds_alternative<gesture::Click>(g[0]));

    g = p.feed(ev(MB::Left, MK::Press, 5, 3), t0 + std::chrono::milliseconds(100), Resolver{fake});
    CHECK(std::get<gesture::Press>(g[0]).count == 2);
    (void)p.feed(ev(MB::Left, MK::Release, 5, 3), t0, Resolver{fake});
    g = p.feed(ev(MB::Left, MK::Press, 5, 3), t0 + std::chrono::milliseconds(200), Resolver{fake});
    CHECK(std::get<gesture::Press>(g[0]).count == 3);
    (void)p.feed(ev(MB::Left, MK::Release, 5, 3), t0, Resolver{fake});

    // too slow ⇒ back to a single click
    g = p.feed(ev(MB::Left, MK::Press, 5, 3), t0 + std::chrono::seconds(2), Resolver{fake});
    CHECK(std::get<gesture::Press>(g[0]).count == 1);
    (void)p.feed(ev(MB::Left, MK::Release, 5, 3), t0, Resolver{fake});
}

void test_capture() {
    std::printf("pointer: drag captures its origin\n");
    Pointer p;
    auto t = Clock::now();
    using MB = maya::MouseButton;
    using MK = maya::MouseEventKind;
    (void)p.feed(ev(MB::Left, MK::Press, 40, 5), t, Resolver{fake});          // on the divider
    CHECK(p.shape() == Shape::col_resize);
    auto g = p.feed(ev(MB::Left, MK::Move, 30, 5), t, Resolver{fake});        // over the text now
    const auto* d = std::get_if<gesture::Drag>(&g[0]);
    CHECK(d && d->phase == gesture::Phase::begin);
    CHECK(d && std::holds_alternative<target::Divider>(d->origin.target));    // still the divider
    CHECK(d && d->over && std::holds_alternative<target::TextArea>(d->over->target));
    CHECK(d && d->dx() == -10);
    CHECK(p.dragging());
    g = p.feed(ev(MB::Left, MK::Move, 28, 5), t, Resolver{fake});
    CHECK(std::get<gesture::Drag>(g[0]).phase == gesture::Phase::move);
    g = p.feed(ev(MB::Left, MK::Release, 28, 5), t, Resolver{fake});
    CHECK(std::get<gesture::Drag>(g[0]).phase == gesture::Phase::end);
    CHECK(!p.dragging());
    // a release after a drag is NOT a click
    bool clicked = false;
    for (const auto& x : g) clicked |= std::holds_alternative<gesture::Click>(x);
    CHECK(!clicked);
}

void test_hover_and_wheel() {
    std::printf("pointer: hover edges, wheel, shapes\n");
    Pointer p;
    auto t = Clock::now();
    using MB = maya::MouseButton;
    using MK = maya::MouseEventKind;
    auto g = p.feed(ev(MB::None, MK::Move, 3, 3), t, Resolver{fake});
    CHECK(g.size() == 1 && std::holds_alternative<gesture::Hover>(g[0]));
    CHECK(p.shape() == Shape::text);
    g = p.feed(ev(MB::None, MK::Move, 4, 3), t, Resolver{fake});
    CHECK(g.empty());                               // same target: no new Hover
    g = p.feed(ev(MB::None, MK::Move, 41, 3), t, Resolver{fake});
    CHECK(g.size() == 1 && p.hovering<target::ScrollBar>().has_value());
    CHECK(p.shape() == Shape::grab);
    g = p.feed(ev(MB::ScrollDown, MK::Press, 5, 5), t, Resolver{fake});
    const auto* w = std::get_if<gesture::Wheel>(&g[0]);
    CHECK(w && w->dy == 1 && w->over && std::holds_alternative<target::TextArea>(w->over->target));
}

void test_target_codec() {
    std::printf("target: HitId isomorphism\n");
    const Target a = target::ModeLineSeg{WindowId{7}, ModeSeg::vc};
    const auto back = decode(encode(a));
    CHECK(back && same(*back, a));
    CHECK(!same(target::Tab{1}, target::Tab{2}));
    CHECK(!same(target::Tab{1}, target::TabClose{1}));
    CHECK(!decode(0x0123).has_value());
}

Window win(int id) { return Window{.id = WindowId{static_cast<std::uint16_t>(id)}}; }

void test_window_tree() {
    std::printf("window tree: split / seam / nudge / delete\n");
    WindowNode root{win(1)};
    CHECK(split_window(root, WindowId{1}, Axis::row, win(2), SplitId{1}));
    CHECK(split_window(root, WindowId{2}, Axis::column, win(3), SplitId{2}));
    int n = 0;
    for_each_window(root, [&](const Window&) { ++n; });
    CHECK(n == 3);
    // window 2 is stacked over 3 ⇒ its mode line is the seam of split 2
    const auto s = seam_below(root, WindowId{2});
    CHECK(s && s->split == SplitId{2} && s->index == 0);
    CHECK(!seam_below(root, WindowId{3}));      // bottom window: nothing below
    CHECK(!seam_below(root, WindowId{1}));      // side-by-side: dividers, not seams

    Split* sp = find_split(root, SplitId{1});
    CHECK(sp != nullptr);
    nudge(*sp, 0, 10, 100);
    CHECK(sp->weights[0] > sp->weights[1]);
    nudge(*sp, 0, 1000, 100);                   // clamped: right side keeps min cells
    CHECK(sp->weights[1] > 0.f);

    CHECK(delete_window(root, WindowId{3}));
    CHECK(find_window(root, WindowId{3}) == nullptr);
    CHECK(delete_window(root, WindowId{2}));
    CHECK(std::holds_alternative<Window>(root.node));   // collapsed to a leaf
}

void test_scroll_bar_math() {
    std::printf("scroll bar: thumb <-> top\n");
    const auto t = ScrollBar::thumb(200, 0, 20);
    CHECK(t.beg == 0 && t.len == 2);
    CHECK(ScrollBar::thumb(200, 180, 20).beg + ScrollBar::thumb(200, 180, 20).len == 20);
    CHECK(ScrollBar::top_for(0, 200, 20) == 0);
    CHECK(ScrollBar::top_for(19, 200, 20) == 180);
    CHECK(ScrollBar::thumb(10, 0, 20).len == 20);   // everything visible
}

void test_text() {
    std::printf("text: columns, words, fontify\n");
    const auto t = Text::make("int main() {\n  return 0; \n}\n", Lang::cpp);
    CHECK(t->line_count() == 4);
    CHECK(!t->syntax(0).empty());                         // `int` got a face
    const Range w = word_at(*t, {0, 5});
    CHECK(w.beg == (Pos{0, 4}) && w.end == (Pos{0, 8})); // "main"
    CHECK(col_at_display("h\u00e9llo", 0, 2) == 2);
    CHECK(display_width_to("\u4e2d\u6587x", 2) == 4);   // wide chars
    const auto el = Text::make("(defun foo () \"doc\" ;; hi\n  nil)", Lang::elisp);
    bool fn = false, str = false, com = false;
    for (const auto& sp : el->syntax(0)) {
        const Face f = face_of(sp.syntax);
        fn |= f == Face::font_lock_function;
        str |= f == Face::font_lock_string;
        com |= f == Face::font_lock_comment;
    }
    CHECK(fn && str && com);
}

/// Render a real frame and check hit regions cover what was painted.
void test_regions_match_paint() {
    std::printf("frame: painted regions resolve\n");
    Window a{.id = WindowId{1}, .selected = true, .buffer = {.name = "a.cpp"}};
    a.vp.text = Text::make("alpha\nbeta\ngamma\n", Lang::cpp);
    Window b{.id = WindowId{2}, .buffer = {.name = "b.el"}};
    b.vp.text = Text::make("(one)\n(two)\n", Lang::elisp);
    Split s{.id = SplitId{1}, .axis = Axis::row};
    s.children.push_back({a});
    s.children.push_back({b});
    Frame f{
        .menu_bar = MenuBar{.titles = {"File", "Edit"}},
        .tab_bar = TabBar{.tabs = {"main"}},
        .windows = WindowTree{.root = WindowNode{std::move(s)}},
    };
    using namespace maya::dsl;
    const auto root = (box()(f.build()) | width(80) | height(20)).build();
    const auto out = maya::render_to_string(root, 80);
    CHECK(out.find("alpha") != std::string::npos);
    CHECK(out.find("(one)") != std::string::npos);

    const auto ta = maya::hit_rect(encode(target::TextArea{WindowId{1}}));
    const auto div = maya::hit_rect(encode(target::Divider{SplitId{1}, 0, Axis::row}));
    const auto ml = maya::hit_rect(encode(target::ModeLine{WindowId{2}}));
    const auto title = maya::hit_rect(encode(target::MenuTitle{MenuId{1}}));
    CHECK(ta && div && ml && title);
    if (ta && div) CHECK(div->x >= ta->x + ta->w);         // divider right of window 1's text
    if (ml) CHECK(ml->y == 18 && ml->h == 1);             // last row above the echo area
    if (title) CHECK(title->y == 0);
    // the resolver used by live programs agrees
    if (ta) {
        const auto hit = resolve_painted({ta->x + 2, ta->y + 1});
        CHECK(hit && std::holds_alternative<target::TextArea>(hit->target) && hit->local == (Cell{2, 1}));
    }
}

} // namespace

namespace {

void test_panel_and_status() {
    std::printf("frame: project panel left, one status bar at the bottom\n");
    Window a{.id = WindowId{1}, .selected = true, .buffer = {.name = "a.cpp", .vc_branch = "main"},
             .mode_line = false};
    a.vp.text = Text::make("alpha\nbeta\n", Lang::cpp);
    a.vp.point = {1, 2};
    Frame f{
        .sidebar = Sidebar{.title = "PROJ", .rows = {{.depth = 0, .name = "src", .dir = true, .open = true},
                                                     {.depth = 1, .name = "a.cpp", .git = 'M', .current = true}}},
        .windows = WindowTree{.root = WindowNode{a}},
        .echo = EchoArea{.state = echo::Message{echo::Severity::info, "hello"},
                         .status = FrameStatus{.window = WindowId{1}, .buffer = a.buffer, .point = a.vp.point}},
    };
    using namespace maya::dsl;
    const auto root = (box()(f.build()) | width(120) | height(20)).build();
    const auto out = maya::render_to_string(root, 120);
    CHECK(out.find("PROJ") != std::string::npos);
    CHECK(out.find("Ln 2, Col 3") != std::string::npos);   // the status bar, 1-based
    const auto row1 = maya::hit_rect(encode(target::SidebarRow{1}));
    const auto ta = maya::hit_rect(encode(target::TextArea{WindowId{1}}));
    const auto pos = maya::hit_rect(encode(target::ModeLineSeg{WindowId{1}, ModeSeg::position}));
    CHECK(row1 && ta && pos);
    if (row1 && ta) CHECK(row1->x + row1->w <= ta->x);         // panel left of the windows
    if (pos) CHECK(pos->y == 19 && pos->x > 60);               // bottom row, right side
    CHECK(!maya::hit_rect(encode(target::ModeLine{WindowId{1}})));   // no per-window mode line
}

void test_tree_menu() {
    std::printf("frame: right-click menu floats over the project panel\n");
    Window a{.id = WindowId{1}, .selected = true, .buffer = {.name = "a.cpp"}, .mode_line = false};
    a.vp.text = Text::make("alpha\n", Lang::cpp);
    Frame f{
        .sidebar = Sidebar{.title = "PROJ", .rows = {{.depth = 0, .name = "src", .dir = true, .open = true},
                                                     {.depth = 1, .name = "a.cpp", .marked = true}}},
        .windows = WindowTree{.root = WindowNode{a}},
    };
    f.layers.push_back({Menu{.id = kTreeMenu,
                             .entries = {menu::Header{"a.cpp"}, menu::Item{.label = "Open", .keys = "RET"},
                                         menu::Item{.label = "Open to the Side", .keys = "o"}, menu::Separator{},
                                         menu::Item{.label = "Delete", .keys = "D"}},
                             .selected = 2},
                        anchor::AtCell{{6, 2}, anchor::Side::over}});
    using namespace maya::dsl;
    const auto root = (box()(f.build()) | width(120) | height(20)).build();
    const auto out = maya::render_to_string(root, 120);
    CHECK(out.find("Open to the Side") != std::string::npos);
    const auto side = maya::hit_rect(encode(target::MenuItem{kTreeMenu, 2}));
    const auto del = maya::hit_rect(encode(target::MenuItem{kTreeMenu, 4}));
    CHECK(side && del);
    if (side) CHECK(side->x <= 8 && side->y >= 2);          // at the pointer, over the panel
    if (side && del) CHECK(del->y > side->y + 1);          // the rule between them
    CHECK(!maya::hit_rect(encode(target::MenuItem{kTreeMenu, 0})));   // the header isn't an item
}

void test_tooltip_wraps() {
    std::printf("tooltip: a hover card wraps at words and ends with its footer\n");
    const auto lines = wrap_words("Draw the visible rows only, so the cost doesn't grow", 20);
    CHECK(lines.size() == 3 && lines[0] == "Draw the visible" && lines[2] == "cost doesn't grow");
    CHECK(wrap_words("", 10).size() == 1);
    const Tooltip t{.title = std::string("Element TextArea::render(int w, int rows) const"),
                    .body = {"Draw the visible rows only, so the cost doesn't grow with the file."},
                    .footer = "eldoc",
                    .max_width = 30};
    const Extent e = t.extent();
    CHECK(e.w <= 30 && e.h >= 8);   // 2 title lines, rule, 3 body lines, footer, border
    using namespace maya::dsl;
    const auto out = maya::render_to_string((box()(t.build()) | width(40) | height(e.h)).build(), 40);
    CHECK(out.find("eldoc") != std::string::npos && out.find("with the file.") != std::string::npos);
}

void test_problems_inline() {
    std::printf("text area: a problem underlines its word and shows at the end of its line\n");
    TextArea ta{.window = WindowId{1}, .selected = false};
    ta.vp.text = Text::make("int x = y;\nint z;\n", Lang::cpp);
    ta.vp.diagnostics = {{{{0, 8}, {0, 9}}, Severity::error, "use of undeclared identifier 'y'"},
                         {{{0, 4}, {0, 5}}, Severity::warning, "unused variable 'x'"}};
    ta.display.fill_column.reset();
    using namespace maya::dsl;
    auto render = [&](int w) { return maya::render_to_string((box()(ta.build()) | width(w) | height(3)).build(), w); };
    const auto out = render(70);
    CHECK(out.find("use of undeclared identifier 'y'") != std::string::npos);   // the worst one wins the line
    CHECK(out.find("unused variable") == std::string::npos);
    const auto ansi = maya::render_to_string_ansi((box()(ta.build()) | width(70) | height(3)).build(), 70);
    CHECK(ansi.find("4m") != std::string::npos || ansi.find(";4") != std::string::npos);   // underline SGR
    CHECK(render(24).find("undeclared") == std::string::npos);   // no room: no sideline
    ta.display.sideline = false;
    CHECK(render(70).find("undeclared") == std::string::npos);
}

void test_extra_cursors() {
    std::printf("text area: the other cursors and their selections are painted\n");
    TextArea ta{.window = WindowId{1}, .selected = true};
    ta.vp.text = Text::make("one\ntwo\n", Lang::plain);
    ta.display.scroll_bar = false;   // its ticks show overlays too
    using namespace maya::dsl;
    const auto with = [&](std::vector<eemacs::core::Overlay> o) {
        ta.vp.decorations = Overlays{std::move(o)};
        return maya::render_to_string_ansi((box()(ta.build()) | width(30) | height(3)).build(), 30);
    };
    using K = OverlayKind;
    const auto none = with({});
    const auto mid = with({{1, 1, 1, 1, K::cursor}});
    const auto end = with({{1, 3, 1, 3, K::cursor}});   // after the line's last character
    CHECK(mid != none);
    CHECK(end != none && end != mid);
    CHECK(with({{1, 0, 1, 2, K::region}}) != with({{1, 0, 1, 2, K::search}}));   // a selection isn't a search match
    // drawn as the caret is, whatever its shape
    ta.display.caret = Display::Caret::none;
    CHECK(with({{1, 1, 1, 1, K::cursor}}) == with({}));
    ta.display.caret = Display::Caret::bar;
    CHECK(with({{1, 1, 1, 1, K::cursor}}) != with({}));
}

void test_palette() {
    std::printf("palette: floats near the top, centred; field, candidates and footer are targets\n");
    Window a{.id = WindowId{1}, .selected = true, .buffer = {.name = "a.cpp"}, .mode_line = false};
    a.vp.text = Text::make("alpha\n", Lang::cpp);
    Frame f{.windows = WindowTree{.root = WindowNode{a}}};
    f.layers.push_back({Palette{.input = "sp",
                                .cursor = 2,
                                .count = "2 results",
                                .hint = "Search matches names",
                                .keys_hint = "Enter run",
                                .list = Completions{.candidates = {{.text = "Split Right", .group = "PANES"},
                                                                   {.text = "Split Down", .group = "PANES"}},
                                                    .rows = 9}},
                        anchor::TopCentre{2}});
    using namespace maya::dsl;
    const auto root = (box()(f.build()) | width(120) | height(30)).build();
    (void)maya::render_to_string(root, 120);
    const auto out = maya::render_to_string((box()(f.build()) | width(120) | height(30)).build(), 120);
    CHECK(out.find("Split Down") != std::string::npos && out.find("2 results") != std::string::npos);
    CHECK(out.find("PANES") != std::string::npos && out.find("Enter run") != std::string::npos);
    const auto panel = maya::hit_rect(encode(target::Palette{}));
    const auto field = maya::hit_rect(encode(target::Minibuffer{}));
    const auto second = maya::hit_rect(encode(target::Candidate{1}));
    CHECK(panel && field && second);
    if (panel) {
        CHECK(panel->y == 2 && panel->w == 76);                          // clamped width, under the top rows
        CHECK(std::abs((panel->x + panel->w / 2) - 60) <= 1);            // centred
    }
    if (field && second) CHECK(second->y > field->y + 1);              // rule and group title between
    // a title takes a line of the list, never the selected candidate's
    Completions full{.selected = 3, .rows = 4};
    for (const char* name : {"one", "two", "three", "four"}) full.candidates.push_back({.text = name, .group = "COMMANDS"});
    CHECK(full.height() == 4);
    const auto lines = maya::render_to_string((box()(full.view()) | width(60) | height(4)).build(), 60);
    CHECK(lines.find("four") != std::string::npos && lines.find("COMMANDS") == std::string::npos);
}

void test_sidebar_filter() {
    std::printf("panel: the filter line sits under the header; the header is a target\n");
    Sidebar s{.title = "PROJ",
              .rows = {{.depth = 0, .name = "src", .dir = true, .open = true},
                       {.depth = 1, .name = "text_area.cpp", .matches = {0, 5, 10}}},
              .filter = Sidebar::Filter{.query = "tac", .count = "1 file"},
              .cursor = 1};
    using namespace maya::dsl;
    const auto root = (box()(Element(s)) | width(28) | height(6)).build();
    const auto out = maya::render_to_string(root, 28);
    CHECK(out.find("tac") != std::string::npos && out.find("1 file") != std::string::npos);
    const auto head = maya::hit_rect(encode(target::SidebarFilter{}));
    const auto file = maya::hit_rect(encode(target::SidebarRow{1}));
    CHECK(head && file);
    if (file) CHECK(file->y == 3);   // header, filter line, folder, then the file
    const auto ansi = maya::render_to_string_ansi((box()(Element(s)) | width(28) | height(6)).build(), 28);
    CHECK(ansi.find("t") != std::string::npos);   // the matched letters are styled runs of their own
}

void test_layouts_restored() {
    std::printf("demo: each tab's panes, cursor and scroll come back from custom.el\n");
    demo::Model m = demo::initial_model();
    eemacs::tui::Window* code = eemacs::tui::find_window(m.tree.root, WindowId{1});
    CHECK(code != nullptr);
    if (!code) return;
    code->vp.point = {30, 4};
    code->vp.top = 25;
    code->tabs = std::vector<TabLine::Tab>{{"README.md", false}, {"text_area.cpp", true}};   // its own tab line
    m.selected = code->id;
    (void)demo::run(m, demo::Command::new_tab);       // tab 2: one pane, split into three
    (void)demo::run(m, demo::Command::split_right);
    (void)demo::run(m, demo::Command::split_below);
    (void)demo::run(m, demo::Command::prev_tab);
    eemacs::core::Config c;
    eemacs::core::save_tabs(c, m.tabs, eemacs::core::Frontend::tui);
    eemacs::core::save_layouts(c, demo::tab_layouts_for_save(m), eemacs::core::Frontend::tui);
    const auto file = eemacs::core::parse_custom(eemacs::core::format_custom(c));   // through the file format

    demo::Model next = demo::initial_model();
    demo::restore_tabs(next, file);
    CHECK(next.tabs.names.size() == 2 && next.tabs.current == 0);
    const eemacs::tui::Window* back = nullptr;
    eemacs::tui::for_each_window(std::as_const(next.tree.root), [&](const eemacs::tui::Window& w) {
        if (!back && w.buffer.name == "text_area.cpp") back = &w;
    });
    CHECK(back && back->vp.point.line == 30 && back->vp.point.col == 4 && back->vp.top == 25);
    CHECK(back && back->tabs && back->tabs->size() == 2 && (*back->tabs)[0].name == "README.md" && back->current_tab == 1);
    CHECK(back && eemacs::tui::find_window(next.tree.root, next.selected) == back);
    (void)demo::run(next, demo::Command::next_tab);   // tab 2's three panes
    int panes = 0;
    eemacs::tui::for_each_window(std::as_const(next.tree.root), [&](const eemacs::tui::Window&) { ++panes; });
    CHECK(panes == 3 && eemacs::tui::find_window(next.tree.root, next.selected) != nullptr);
}

void test_start_page() {
    std::printf("page: start page rows are click targets\n");
    Window w{.id = WindowId{3}, .selected = true, .buffer = {.name = "Welcome"}, .mode_line = false};
    w.page = Page{.tagline = "hello there",
                  .actions = {{"*", "Quick Open", "Find a file", "Ctrl+X, p, f"}, {"", "", "", ""}},
                  .recent = {{"a.cpp", "src"}},
                  .footer = "Coming from Emacs?",
                  .footer_link = "Turn on Emacs Mode"};
    using namespace maya::dsl;
    const auto root = (box()(Element(w)) | width(90) | height(24)).build();
    const auto out = maya::render_to_string(root, 90);
    CHECK(out.find("Quick Open") != std::string::npos && out.find("Ctrl+X, p, f") != std::string::npos);
    CHECK(out.find("Turn on Emacs Mode") != std::string::npos);
    CHECK(maya::hit_rect(encode(target::PageAction{WindowId{3}, 0})).has_value());
    CHECK(maya::hit_rect(encode(target::PageAction{WindowId{3}, 1})).has_value());   // the footer link
    CHECK(maya::hit_rect(encode(target::PageRecent{WindowId{3}, 0})).has_value());
    CHECK(!maya::hit_rect(encode(target::TextArea{WindowId{3}})));               // a page, not text
}

void test_settings_page() {
    std::printf("page: settings — a switch, a choice per option, a theme list\n");
    Window w{.id = WindowId{4}, .selected = true, .buffer = {.name = "Settings"}, .mode_line = false};
    w.page = Page{.title = "Settings", .badge = "*"};
    w.page->settings = {
        {"APPEARANCE", {{.title = "Theme", .options = {"one", "two"}, .value = 1, .themes = true}}},
        {"EDITOR", {{.title = "Line numbers", .options = {"Relative", "Absolute", "Off"}},
                    {.title = "Highlight current line", .value = 1}}},
    };
    using namespace maya::dsl;
    const auto root = (box()(Element(w)) | width(90) | height(60)).build();
    const auto out = maya::render_to_string(root, 90);
    const auto hl = out.find("Highlight current line");
    const auto eol = out.find('\n', hl);
    CHECK(out.find("Absolute") != std::string::npos && hl != std::string::npos &&
          out.substr(hl, eol - hl).ends_with("on"));   // the switch reads "on" at the row's end
    CHECK(maya::hit_rect(encode(target::PageSetting{WindowId{4}, 0, 1})).has_value());   // theme "two"
    const auto rel = maya::hit_rect(encode(target::PageSetting{WindowId{4}, 1, 0}));
    const auto abs_ = maya::hit_rect(encode(target::PageSetting{WindowId{4}, 1, 1}));
    CHECK(rel && abs_ && rel->y == abs_->y && rel->x < abs_->x);                       // segments side by side
    CHECK(maya::hit_rect(encode(target::PageSetting{WindowId{4}, 2, 0})).has_value());   // the switch row

    // init.el sets it: shown with where, and no longer a click target
    w.page->settings[1].items[1].locked = "Set in init.el, line 3";
    const auto root2 = (box()(Element(w)) | width(90) | height(60)).build();
    const auto out2 = maya::render_to_string(root2, 90);
    CHECK(out2.find("Set in init.el, line 3") != std::string::npos);
    CHECK(!maya::hit_rect(encode(target::PageSetting{WindowId{4}, 2, 0})).has_value());

    // tabs: a strip of chips over the open tab's rows; a row keeps its real index
    w.page->tabs = {"Appearance", "Editor"};
    w.page->tab = 1;
    w.page->tab_summary = "How code is drawn";
    w.page->settings = {{"LINES", {{.title = "Highlight current line", .value = 1, .index = 7}}}};
    const auto root3 = (box()(Element(w)) | width(90) | height(60)).build();
    const auto out3 = maya::render_to_string(root3, 90);
    CHECK(out3.find("Appearance") != std::string::npos && out3.find("How code is drawn") != std::string::npos);
    CHECK(maya::hit_rect(encode(target::PageTab{WindowId{4}, 0})).has_value());
    CHECK(maya::hit_rect(encode(target::PageSetting{WindowId{4}, 7, 0})).has_value());
    CHECK(!maya::hit_rect(encode(target::PageSetting{WindowId{4}, 0, 0})).has_value());

    // the demo: each setting sits on one tab; clicking a tab switches; Tab cycles; settings take effect
    demo::Model m = demo::initial_model();
    m.overlay = demo::overlay::None{};
    std::size_t rows = 0;
    for (int t = 0; t < static_cast<int>(eemacs::core::setting_tabs().size()); ++t) {
        m.settings_tab = t;
        for (const auto& g : demo::settings_page(m).settings) rows += g.items.size();
    }
    CHECK(rows == demo::offered_settings().size());
    demo::show_settings_tab(m, -1);
    CHECK(m.settings_tab == 4);   // wraps
    using S = eemacs::core::Setting;
    demo::change_setting(m, S::menu_bar, 0);
    demo::change_setting(m, S::status_bar, 2);
    demo::change_setting(m, S::panel_width, 2);
    demo::change_setting(m, S::workspace_tabs, 1);
    const auto f = demo::frame(m);
    CHECK(!f.menu_bar && f.tab_bar && f.sidebar && f.sidebar->width == 36 && !f.echo.status);
    demo::change_setting(m, S::hover_cards, 0);
    CHECK(!demo::hover_delay(m));
    const auto snap = demo::settings_snapshot(m);
    CHECK(snap.get("menu-bar-mode") == "nil" && snap.get("eemacs-status-bar") == "'mode-line");
    CHECK(!snap.get("eemacs-ui-font-size"));   // a GUI-only setting isn't the terminal's to write
}

void test_chooser() {
    std::printf("chooser: centred, two cards side by side\n");
    Window a{.id = WindowId{1}, .selected = true, .buffer = {.name = "a.cpp"}};
    a.vp.text = Text::make("alpha\n", Lang::cpp);
    Frame f{.windows = WindowTree{.root = WindowNode{a}}};
    f.layers.push_back({Chooser{.title = "Pick", .subtitle = "one of two",
                                .options = {{"New", "plain", {"a"}}, {"Emacs", "keys", {"b"}}}},
                        anchor::Centered{}});
    using namespace maya::dsl;
    const auto root = (box()(f.build()) | width(120) | height(30)).build();
    const auto out = maya::render_to_string(root, 120);
    CHECK(out.find("Pick") != std::string::npos);
    const auto c0 = maya::hit_rect(encode(target::ChooserOption{0}));
    const auto c1 = maya::hit_rect(encode(target::ChooserOption{1}));
    CHECK(c0 && c1);
    if (c0 && c1) {
        CHECK(c0->y == c1->y && c0->x + c0->w <= c1->x);               // side by side
        const int mid = (c0->x + c1->x + c1->w) / 2;
        CHECK(mid > 50 && mid < 70);                                   // centred on a 120-wide screen
    }
}

void test_typing() {
    std::printf("demo: typing edits the buffer; marks and problems follow; a run undoes as one\n");
    demo::Model m = demo::initial_model();
    m.overlay = demo::overlay::None{};
    eemacs::tui::Window* w = eemacs::tui::find_window(m.tree.root, WindowId{1});
    CHECK(w && w->buffer.name == "text_area.cpp");
    if (!w) return;
    m.selected = w->id;
    const auto key = [&](maya::Key k, bool ctrl = false) { return demo::update(m, demo::Key{{.key = k, .mods = {.ctrl = ctrl}}}); };
    const auto ch = [](char32_t c) { return maya::Key{maya::CharKey{c}}; };
    const auto sk = [](maya::SpecialKey s) { return maya::Key{s}; };
    const auto* b = demo::buffer_named(m, "text_area.cpp");
    const std::string line0 = std::string(b->text->line(0));
    const int lines = b->text->line_count();
    const auto before = demo::problems_now(m);
    CHECK(!before.empty());

    w->vp.point = {0, 0};
    (void)key(ch(U'a'));
    (void)key(ch(U'\u00e9'));   // a code point, not a byte
    b = demo::buffer_named(m, "text_area.cpp");
    CHECK(b->text->line(0) == "a\u00e9" + line0 && w->vp.point.col == 2 && m.undo.depth() == 1 && m.undo.unsaved());
    CHECK(std::ranges::any_of(w->vp.fringe, [](const FringeAt& f) { return f.line == 0 && f.mark == FringeMark::modified; }));
    // Enter at the start of line 1: every problem below moves down with its line
    w->vp.point = {1, 0};
    (void)key(sk(maya::SpecialKey::Enter));
    b = demo::buffer_named(m, "text_area.cpp");
    const auto after = demo::problems_now(m);
    CHECK(b->text->line_count() == lines + 1 && m.undo.depth() == 2 && after.size() == before.size());
    bool moved = after.size() == before.size();
    for (std::size_t i = 0; moved && i < after.size(); ++i) moved = after[i].line == before[i].line + 1;
    CHECK(moved);
    CHECK(w->vp.diagnostics.size() == after.size() && w->vp.diagnostics[0].range.beg.line == after[0].line);
    // undo puts both back, one step each
    (void)demo::run(m, demo::Command::undo);
    (void)demo::run(m, demo::Command::undo);
    b = demo::buffer_named(m, "text_area.cpp");
    CHECK(b->text->line(0) == line0 && b->text->line_count() == lines && demo::problems_now(m).size() == before.size());
    CHECK(!std::ranges::any_of(w->vp.fringe, [](const FringeAt& f) { return f.line == 0 && f.mark == FringeMark::modified; }));
    // Enter keeps the indentation; Backspace joins lines back
    int ind = -1;
    for (int i = 0; i < b->text->line_count() && ind < 0; ++i)
        if (b->text->line(i).starts_with("    ") && b->text->line(i).size() > 8) ind = i;
    CHECK(ind >= 0);
    if (ind < 0) return;
    const int end = col_count(b->text->line(ind));
    w->vp.point = {ind, end};
    (void)key(sk(maya::SpecialKey::Enter));
    b = demo::buffer_named(m, "text_area.cpp");
    CHECK(b->text->line(ind + 1).starts_with("    ") && w->vp.point.line == ind + 1 && w->vp.point.col >= 4);
    // the new line is added; the line it was opened from isn't changed
    CHECK(std::ranges::any_of(w->vp.fringe, [&](const FringeAt& f) { return f.line == ind + 1 && f.mark == FringeMark::added; }));
    const int depth = static_cast<int>(m.undo.depth());
    while (w->vp.point.line != ind) (void)key(sk(maya::SpecialKey::Backspace));
    b = demo::buffer_named(m, "text_area.cpp");
    CHECK(b->text->line_count() == lines && w->vp.point.col == end && static_cast<int>(m.undo.depth()) == depth + 1);
    // a selection: typing replaces it; C-w cuts it to the clipboard
    w->vp.mark = Pos{0, 0};
    w->vp.point = {0, 2};
    (void)key(ch(U'X'));
    b = demo::buffer_named(m, "text_area.cpp");
    CHECK(b->text->line(0) == "X" + line0.substr(2) && !w->vp.mark);
    w->vp.mark = Pos{0, 0};
    w->vp.point = {0, 1};
    const auto cut = key(ch(U'w'), true);
    CHECK(demo::buffer_named(m, "text_area.cpp")->text->line(0) == line0.substr(2));
    (void)cut;
    // a paste is one step, and a read-only buffer says so
    const auto d0 = m.undo.depth();
    (void)demo::update(m, demo::Paste{"one\ntwo"});
    b = demo::buffer_named(m, "text_area.cpp");
    CHECK(b->text->line(0) == "one" && b->text->line(1).starts_with("two") && m.undo.depth() == d0 + 1);
    demo::Buffer* readme = nullptr;
    for (auto& x : m.buffers)
        if (x.info.name == "README.md") readme = &x;
    CHECK(readme != nullptr);
    if (!readme) return;
    demo::show(m, *w, *readme);
    const std::string top = std::string(readme->text->line(0));
    (void)key(ch(U'z'));
    CHECK(readme->text->line(0) == top);
    const auto* msg = std::get_if<echo::Message>(&m.echo);
    CHECK(msg && msg->text.find("read-only") != std::string::npos);
}

} // namespace

int main() {
    test_click_and_multiclick();
    test_capture();
    test_hover_and_wheel();
    test_target_codec();
    test_window_tree();
    test_scroll_bar_math();
    test_text();
    test_regions_match_paint();
    test_panel_and_status();
    test_tree_menu();
    test_tooltip_wraps();
    test_problems_inline();
    test_extra_cursors();
    test_palette();
    test_sidebar_filter();
    test_layouts_restored();
    test_start_page();
    test_settings_page();
    test_chooser();
    test_typing();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
