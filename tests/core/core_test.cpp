// eemacs-core-tests — the frontend-independent layer: names, keys, search.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <fstream>

#include <eemacs/core/word_diff.hpp>
#include <eemacs/core/commands.hpp>
#include <eemacs/core/config.hpp>
#include <eemacs/core/fuzzy.hpp>
#include <eemacs/core/project.hpp>
#include <eemacs/core/git.hpp>
#include <eemacs/core/settings.hpp>
#include <eemacs/core/themes.hpp>
#include <eemacs/core/hover.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/palette.hpp>
#include <eemacs/core/engine_view.hpp>
#include <eemacs/core/clipboard.hpp>
#include <eemacs/core/tree_menu.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/core/changes.hpp>
#include <eemacs/core/layout.hpp>
#include <eemacs/core/undo.hpp>
#include <eemacs/core/quit.hpp>
#include <eemacs/core/edit.hpp>
#include <eemacs/core/document.hpp>
#include <eemacs/core/language_words.hpp>
#include <eemacs/core/brackets.hpp>
#include <eemacs/core/overlay.hpp>
#include <eemacs/core/line_scroll.hpp>
#include <eemacs/core/change_bars.hpp>
#include <eemacs/core/display.hpp>
#include <eemacs/core/file_index.hpp>
#include <eemacs/core/markdown.hpp>
#include <eemacs/core/colour_literals.hpp>
#include <eemacs/core/frame_plan.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/program_title.hpp>

namespace {

int g_failed = 0, g_passed = 0;

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (cond) ++g_passed;                                                               \
        else { ++g_failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

using namespace eemacs::core;

void test_table() {
    std::printf("table: every command named both ways, unique names\n");
    for (const auto& c : commands()) {
        CHECK(!c.name.empty() && !c.title.empty() && !c.summary.empty());
        CHECK(&info(c.id) == &c);
        CHECK(command_named(c.name) == c.id);
        CHECK(command_named(c.title) == c.id);
        CHECK(command_named(beginner_name(c.id)) == c.id);
    }
    CHECK(friendly_theme("eemacs-mocha") == "Mocha" && friendly_theme("tokyo-night") == "Tokyo Night");
    {   // the theme catalogue: every name once, old names still found, each a loadable theme file
        const auto specs = theme_specs();
        CHECK(specs.size() >= 60);
        for (std::size_t i = 0; i < specs.size(); ++i) {
            CHECK(!specs[i].title.empty() && theme_spec(specs[i].name) == &specs[i]);
            for (std::size_t j = i + 1; j < specs.size(); ++j) CHECK(specs[i].name != specs[j].name && specs[i].title != specs[j].title);
            const std::string lisp = theme_lisp(specs[i]);
            CHECK(lisp.find("(deftheme " + std::string(specs[i].name) + " ") != std::string::npos);
            CHECK(lisp.find("(provide-theme '" + std::string(specs[i].name) + ")") != std::string::npos);
            CHECK(std::ranges::count(lisp, '(') == std::ranges::count(lisp, ')'));
        }
        CHECK(theme_spec("tokyonight-night") == theme_spec("tokyo-night") && theme_spec("catppuccin-mocha") == theme_spec("eemacs-mocha"));
        CHECK(theme_spec("no-such-theme") == nullptr);
        CHECK(friendly_theme("rose-pine") == "Ros\u00e9 Pine" && friendly_theme("some-package-theme") == "Some Package Theme");
    }
    // a command the frontend doesn't run itself keeps its Lisp name
    CHECK(command_titles_lisp().find("(load-theme ") != std::string::npos);
    const Command own[] = {Command::load_theme};
    CHECK(command_titles_lisp(own).find("(eemacs-ui-load-theme ") != std::string::npos);
    for (const auto& b : c_x_map())
        if (b.command) CHECK(info(*b.command).name == b.description);
    // every prefix map: a command's binding is its own key sequence in the command table
    for (const std::string_view p : {"C-x", "C-x p", "C-x t", "C-x v", "M-g", "C-c"}) {
        CHECK(!prefix_map(p).empty());
        for (const auto& b : prefix_map(p))
            if (b.command) {
                CHECK(info(*b.command).name == b.description);
                if (p != "C-x") CHECK(info(*b.command).keys == std::string(p) + " " + std::string(b.key));
            }
    }
    CHECK(binding_for("M-g", "n") && binding_for("M-g", "n")->command == Command::next_problem);
    CHECK(binding_for("C-x", "p") && binding_for("C-x", "p")->prefix && !binding_for("C-x", "zz"));
    CHECK(prefix_map("C-z").empty());
    {
        // workspace tabs: Emacs's tab-bar semantics
        Tabs t;
        CHECK(!t.close() && t.names.size() == 1);            // never the last one
        t.add();
        CHECK(t.names == std::vector<std::string>({"main", "tab 2"}) && t.current == 1);
        t.select(0);
        t.add();                                            // after the current one, first free number
        CHECK(t.names == std::vector<std::string>({"main", "tab 3", "tab 2"}) && t.current == 1);
        t.next(); t.next();
        CHECK(t.current == 0);                              // wraps
        t.previous();
        CHECK(t.current == 2);
        CHECK(t.close() && t.current == 1 && t.names.size() == 2);   // the one to the left
        t.rename("notes");
        CHECK(t.current_name() == "notes" && tab_message(t, true) == "Tab 2 of 2: notes");
        CHECK(t.close_others() == 1 && t.names == std::vector<std::string>({"notes"}) && t.current == 0);
        CHECK(t.ids.size() == t.names.size());
        // ids are stable: they follow their tab through adds and closes, and never repeat
        Tabs u = Tabs::named({"main", "notes", "magit"});
        CHECK(u.ids == std::vector<int>({0, 1, 2}) && u.current_id() == 0);
        u.select(1);
        u.add();                                            // between notes and magit
        CHECK(u.ids == std::vector<int>({0, 1, 3, 2}) && u.current_id() == 3);
        CHECK(u.close() && u.current_id() == 1 && u.ids == std::vector<int>({0, 1, 2}));
        u.add();
        CHECK(u.current_id() == 4);                         // 3 is never reused
        u.select(0);
        CHECK(u.close_at(2) && u.current_id() == 0);        // closing another tab keeps this one
        u.select(2);
        const int keep = u.current_id();
        CHECK(u.close_at(0) && u.current_id() == keep);     // even when it's to the left
        // remembered in custom.el, per frontend; strings escaped like Lisp
        const std::vector<std::string> odd = {"main", "say \"hi\"", "back\\slash"};
        CHECK(lisp_string_list(odd) == "'(\"main\" \"say \\\"hi\\\"\" \"back\\\\slash\")");
        CHECK(parse_lisp_string_list(lisp_string_list(odd)) == odd);
        CHECK(!parse_lisp_string_list("'(main)") && !parse_lisp_string_list("t") && !parse_lisp_string_list("'(\"a\""));
        Tabs saved = Tabs::named({"main", "notes", "magit"});
        saved.select(2);
        Config cfg;
        save_tabs(cfg, saved, Frontend::tui);
        CHECK(cfg.get("eemacs-tui-tabs") == "'(\"main\" \"notes\" \"magit\")" && cfg.get("eemacs-tui-current-tab") == "2");
        const auto back = restore_tabs(parse_custom(format_custom(cfg)), Frontend::tui);   // through the file format
        CHECK(back && back->names == saved.names && back->current == 2 && back->ids.size() == 3);
        CHECK(!restore_tabs(cfg, Frontend::gui));             // the other frontend's tabs are its own
        cfg.set("eemacs-tui-current-tab", "9");
        CHECK(restore_tabs(cfg, Frontend::tui)->current == 2);   // clamped
        // each tab's panes, as Lisp in custom.el
        using LK = LayoutNode::Kind;
        LayoutNode right{LK::column, {}, false, {2.0f, 1.0f},
                         {LayoutNode::window("README.md"), LayoutNode::window("say \"hi\".el")}};
        LayoutNode lay{LK::row, {}, false, {1.15f, 1.0f}, {LayoutNode::window("text_area.cpp", true), right}};
        CHECK(lay.windows() == 3);
        CHECK(layout_to_lisp(lay) == "(row (1.15 1) (window \"text_area.cpp\" t) (column (2 1) (window \"README.md\") "
                                     "(window \"say \\\"hi\\\".el\")))");
        CHECK(layout_from_lisp(layout_to_lisp(lay)) == lay);
        CHECK(layout_from_lisp("'(window \"a\")") == LayoutNode::window("a"));
        CHECK(!layout_from_lisp("(row (1))") && !layout_from_lisp("(frame)") && !layout_from_lisp("(window a)"));
        CHECK(!layout_from_lisp("(row (0 1) (window \"a\") (window \"b\"))"));   // weights must be positive
        const std::vector<std::optional<LayoutNode>> per_tab = {lay, std::nullopt, LayoutNode::window("x")};
        Config lc;
        save_layouts(lc, per_tab, Frontend::gui);
        CHECK(restore_layouts(parse_custom(format_custom(lc)), Frontend::gui) == per_tab);
        CHECK(restore_layouts(lc, Frontend::tui).empty());
        // a pane's cursor and scroll position travel with it
        LayoutNode at = LayoutNode::window("text_area.cpp", true);
        at.line = 27; at.col = 18; at.top = 21;
        CHECK(layout_to_lisp(at) == "(window \"text_area.cpp\" t :point (27 18) :top 21)");
        CHECK(layout_from_lisp(layout_to_lisp(at)) == at);
        const auto older = layout_from_lisp("(window \"a\" t)");   // files from before: still read
        CHECK(older && older->selected && older->line == 0 && older->top == 0);
        const auto newer = layout_from_lisp("(window \"a\" :future (1 2) :top 3)");   // unknown keys skipped
        CHECK(newer && newer->top == 3);
        CHECK(!layout_from_lisp("(window \"a\" :point (1))") && !layout_from_lisp("(window \"a\" :top -2)"));
        // the pane's own tab line: its files, or nil for none; absent in older files
        LayoutNode tabbed = LayoutNode::window("a.cpp");
        tabbed.tabs = std::vector<std::string>{"a.cpp", "say \"b\".md"};
        CHECK(layout_to_lisp(tabbed) == "(window \"a.cpp\" :tabs (\"a.cpp\" \"say \\\"b\\\".md\"))");
        CHECK(layout_from_lisp(layout_to_lisp(tabbed)) == tabbed);
        LayoutNode bare = LayoutNode::window("a.cpp");
        bare.tabs = std::vector<std::string>{};
        CHECK(layout_to_lisp(bare) == "(window \"a.cpp\" :tabs nil)" && layout_from_lisp(layout_to_lisp(bare)) == bare);
        CHECK(!layout_from_lisp("(window \"a\")")->tabs && !layout_from_lisp("(window \"a\" :tabs (b))"));
    }
    {
        // version-control hunks from gutter marks (diff-hl)
        using K = ChangeKind;
        const std::vector<ChangedLine> marks = {{24, K::added}, {21, K::modified}, {22, K::modified}, {23, K::added},
                                                {41, K::removed}, {22, K::modified}, {42, K::removed}};
        const auto h = change_hunks(marks);
        CHECK(h.size() == 4);                                // removed lines stay separate hunks
        CHECK(h[0].first == 21 && h[0].last == 22 && h[0].kind == K::modified);
        CHECK(h[1].first == 23 && h[1].lines() == 2 && h[1].kind == K::added);
        CHECK(change_summary(h, true) == "4 changes: 2 lines added, 2 changed, 2 deletions");
        CHECK(change_summary({}, true) == "No changes since the last commit");
        CHECK(hunk_message(h, 1, false, true) == "Change 2 of 4 \u00B7 2 lines added");
        CHECK(hunk_message(h, 0, true, true).starts_with("Back to the first"));
        // gutter cards: what a line used to be
        const auto hist = sample_history(false);
        CHECK(!hist.empty() && !sample_history(true).empty());
        const auto mod = change_card(K::modified, hist[1].was, true);
        CHECK(mod.title == "Changed since the last commit" && mod.body.size() == 2 && mod.body[0] == "Was:");
        CHECK(mod.body[1].find("int width, int height") != std::string::npos);
        const auto add = change_card(K::added, {}, false);
        CHECK(add.title == "diff-hl: added" && add.footer.find("C-x v ]") != std::string::npos);
        CHECK(change_card(K::removed, hist[2].was, true).body.size() == 3);   // "Removed:" + two lines
        // reverting: a modified hunk whose lines all have their old text can be; others can't
        const auto plan = revert_plan(Hunk{21, 22, K::modified}, hist);
        CHECK(plan && plan->size() == 2 && (*plan)[1].line == 22 && (*plan)[1].was.find("int width") != std::string_view::npos);
        CHECK(!revert_plan(Hunk{23, 24, K::added}, hist) && !revert_plan(Hunk{41, 41, K::removed}, hist));
        CHECK(!revert_plan(Hunk{20, 22, K::modified}, hist));   // line 20 has no old text
        CHECK(revert_message(2, true) == "Put back 2 lines as they were in the last commit");
        CHECK(revert_refusal(K::added, true).find("editing core") != std::string::npos);
        const auto cmenu = change_menu(K::added, false, false);
        CHECK(cmenu.front().kind == ChangeMenuRow::Kind::header && cmenu[1].action == ChangeAction::revert && !cmenu[1].enabled);
        CHECK(cmenu[1].keys == "C-x v n" && change_menu(K::modified, true, true)[1].keys.empty());
        // a problem whose word left its line is gone
        const std::vector<std::string> buf = {"int a;", "int b = c;"};
        const std::vector<SampleProblem> ps = {{0, "a", ProblemSeverity::warning, "unused a"}, {1, "q", ProblemSeverity::error, "no q"}};
        const auto live = live_problems(ps, [&](int i) { return std::string_view(buf[static_cast<std::size_t>(i)]); });
        CHECK(live.size() == 1 && live[0].word == "a");
        // undo history: undo gives "before", redo "after"; a new step drops the redo
        UndoHistory<int> u;
        CHECK(!u.can_undo() && !u.undo() && !u.redo());
        u.record(1, 2, "one");
        u.record(2, 3, "two");
        auto s1 = u.undo();
        CHECK(s1 && s1->before == 2 && s1->label == "two" && u.can_redo());
        auto s2 = u.redo();
        CHECK(s2 && s2->after == 3 && !u.can_redo());
        (void)u.undo();
        u.record(2, 9, "other");
        CHECK(!u.can_redo() && u.depth() == 2);
        CHECK(undo_message(revert_label(2), false, true) == "Undid putting back 2 lines");
        CHECK(undo_message("x", true, false) == "Redo" && nothing_to_undo(false, false) == "No further undo information");
        // saved state: the start is saved; an edit isn't; save; undo past it isn't either
        UndoHistory<int> h2;
        CHECK(!h2.unsaved());
        h2.record(0, 1, "a");
        CHECK(h2.unsaved() && h2.done().size() == 1);
        h2.mark_saved();
        CHECK(!h2.unsaved());
        (void)h2.undo();
        CHECK(h2.unsaved());
        (void)h2.redo();
        CHECK(!h2.unsaved());                      // back to what was saved
        (void)h2.undo();
        h2.record(0, 5, "b");                      // a different edit at the same depth
        CHECK(h2.unsaved());
        // the quit question
        const std::vector<std::string> one = {"text_area.cpp"}, three = {"a", "b", "c"};
        const auto qq = quit_question(one, true);
        CHECK(qq.options.size() == 2 && qq.options[0].title == "Keep editing" && qq.options[0].points[0] == "Unsaved: text_area.cpp");
        CHECK(quit_question(one, false).title == "Modified buffers exist; exit anyway?");
        CHECK(files_phrase(three) == "3 files" && files_phrase(std::vector<std::string>{"a", "b"}) == "a and b");
        CHECK(save_message("x.cpp", false).starts_with("Wrote x.cpp") && nothing_to_save(false) == "(No changes need to be saved)");
    }
    {   // editing: insert, Enter, Backspace across a line, Delete, a selection; code points, not bytes
        const std::vector<std::string> t = {"ab", "c\u2014d", "e"};
        auto e = replace_range(t, {1, 2}, {1, 2}, "X");
        CHECK(e.lines.size() == 1 && e.lines[0] == "c\u2014Xd" && e.point == (TextPos{1, 3}) && e.first == 1 && e.shift() == 0 && e.changed);
        e = replace_range(t, {0, 1}, {0, 1}, "\n  ");
        CHECK(e.lines.size() == 2 && e.lines[0] == "a" && e.lines[1] == "  b" && applied(t, e).size() == 4 && e.point == (TextPos{1, 2}) && e.shift() == 1);
        CHECK(moved_line(e, 2) == 3 && moved_line(e, 0) == 0 && touched_line(e, 1) && !touched_line(e, 2));
        e = delete_backward(t, {1, 0});
        CHECK(e.lines.size() == 1 && e.lines[0] == "abc\u2014d" && applied(t, e).size() == 2 && e.point == (TextPos{0, 2}) && e.shift() == -1);
        CHECK(!moved_line(e, 1) && follow_line(e, 1) == 0 && moved_line(e, 2) == 1 && follow_line(e, -1) == -1);
        CHECK(!delete_backward(t, {0, 0}).changed && !delete_forward(t, {2, 1}).changed);
        CHECK(delete_forward(t, {1, 1}).lines[0] == "cd" && delete_forward(t, {0, 2}).lines[0] == "abc\u2014d");
        e = replace_range(t, {2, 1}, {0, 1}, "Z");   // either order
        CHECK(e.lines.size() == 1 && e.lines[0] == "aZ" && e.removed == 2 && applied(t, e).size() == 1);
        // change tracking: first edit remembers the line; Enter adds lines; editing back clears it
        const std::vector<std::string> src = {"one", "two", "three"};
        const std::vector<ChangedLine> marks = {{2, ChangeKind::added}};
        auto st = line_states(marks, {});
        e = replace_range(src, {0, 3}, {0, 3}, "!");
        track_edit(st, e, src[static_cast<std::size_t>(e.first)]);
        CHECK(st.size() == 2 && st[0].kind == ChangeKind::modified && st[0].was[0] == "one" && st[1].line == 2);
        const auto after = applied(src, e);
        const auto e2 = delete_backward(after, {0, 4});
        track_edit(st, e2, after[0]);
        CHECK(st.size() == 1 && st[0].line == 2);   // back to "one"
        e = replace_range(src, {1, 3}, {1, 3}, "\n");   // Enter at the end of "two"
        st = line_states(marks, {});
        track_edit(st, e, src[static_cast<std::size_t>(e.first)]);
        CHECK(st.size() == 2 && st[0].line == 2 && st[0].kind == ChangeKind::added && st[1].line == 3);
        e = replace_range(src, {1, 0}, {1, 0}, "\n");   // Enter at its start: the new line is above
        st = {};
        track_edit(st, e, src[static_cast<std::size_t>(e.first)]);
        CHECK(st.size() == 1 && st[0].line == 1 && st[0].kind == ChangeKind::added);
        CHECK(moved_line(e, 1) == 2 && follow_line(e, 2) == 3);   // "two" went down, and what's pinned to it
        CHECK(history_of(line_states(marks, {})).empty());
        // undo merging: a run of typing is one step until something else is recorded or it's saved
        UndoHistory<int> u3;
        u3.record(0, 1, "typing");
        CHECK(u3.merge_last(2) && u3.depth() == 1 && u3.done().back().after == 2);
        u3.mark_saved();
        CHECK(!u3.merge_last(3));
        const std::optional<EditRun> run = EditRun{"a", EditKind::typing, {0, 2}, 1, 1};
        CHECK(continues(run, "a", EditKind::typing, {0, 2}, 1) && !continues(run, "a", EditKind::deleting, {0, 2}, 1));
        CHECK(!continues(run, "a", EditKind::typing, {0, 3}, 1) && !continues(run, "a", EditKind::typing, {0, 2}, 2));
        CHECK(read_only_message("README.md", false) == "Buffer is read-only: README.md");
    }
    {   // the document: persistent lines, stable ids, incremental syntax that equals a full relex
        std::string src;
        for (int i = 0; i < 300; ++i) src += "int f" + std::to_string(i) + "() { return " + std::to_string(i) + "; } // c\n";
        src += "/* open\nstill comment\n*/ int after = 1;";
        const Document d0 = Document::from(src, Lang::cpp);
        CHECK(d0.line_count() == 303 && d0.line(5).starts_with("int f5()") && d0.text() == src);
        CHECK(!d0.syntax(0).empty() && d0.syntax(0).front().syntax == Syntax::type);
        CHECK(d0.syntax(301).size() == 1 && d0.syntax(301).front().syntax == Syntax::comment);   // inside /* */
        // type a character mid-file: one line relexed, its id kept, its version bumped, others untouched
        int relexed = -1;
        const Document d1 = d0.apply(replace_range(d0, {150, 0}, {150, 0}, "x"), &relexed);
        CHECK(relexed == 1 && d1.line(150).starts_with("xint") && d0.line(150).starts_with("int"));   // d0 intact
        CHECK(d1.stamp(150).id == d0.stamp(150).id && d1.stamp(150).version == d0.stamp(150).version + 1);
        CHECK(d1.stamp(149) == d0.stamp(149) && d1.stamp(151) == d0.stamp(151));
        // open a block comment: everything below changes colour (relexed until the end)
        const Document d2 = d1.apply(replace_range(d1, {10, 0}, {10, 0}, "/*"), &relexed);
        CHECK(relexed > 280 && d2.syntax(200).size() == 1 && d2.syntax(200).front().syntax == Syntax::comment);
        CHECK(d2.stamp(200).id == d1.stamp(200).id && d2.stamp(200).version == d1.stamp(200).version + 1);
        // the incremental result equals lexing the edited text from scratch, line for line
        const Document fresh = Document::from(d2.text(), Lang::cpp);
        bool same = fresh.line_count() == d2.line_count();
        for (int i = 0; same && i < fresh.line_count(); ++i)
            same = std::ranges::equal(fresh.syntax(i), d2.syntax(i)) && fresh.line(i) == d2.line(i);
        CHECK(same);
        // bounded to the screen: the edit relexes only through line 40, the rest is marked stale
        // and finished in idle slices, ending identical to a full relex
        Document d2b = d1.apply(replace_range(d1, {10, 0}, {10, 0}, "/*"), &relexed, 40);
        CHECK(relexed == 31 && d2b.stale_from() == 41);
        CHECK(d2b.syntax(30).size() == 1 && d2b.syntax(30).front().syntax == Syntax::comment);
        int guard = 0;
        while (d2b.stale_from() && ++guard < 100) d2b = d2b.lex_more(50);
        CHECK(!d2b.stale_from() && guard == 6);
        bool same_b = true;
        for (int i = 0; same_b && i < fresh.line_count(); ++i) same_b = std::ranges::equal(fresh.syntax(i), d2b.syntax(i));
        CHECK(same_b);
        // Enter and Backspace across chunk boundaries keep the text and line ids straight
        Document d3 = d0;
        for (int k = 0; k < 70; ++k) d3 = d3.apply(replace_range(d3, {60, 2}, {60, 2}, "\n"));
        CHECK(d3.line_count() == 373 && d3.line(60) == "in" && d3.stamp(60).id == d0.stamp(60).id);
        CHECK(d3.line(130).starts_with("t f60") && d3.line(131) == d0.line(61) && d3.stamp(131).id == d0.stamp(61).id);
        for (int k = 0; k < 70; ++k) d3 = d3.apply(delete_backward(d3, {61, 0}));
        CHECK(d3.text() == src);
        const Document fresh3 = Document::from(d3.text(), Lang::cpp);
        bool same3 = true;
        for (int i = 0; same3 && i < fresh3.line_count(); ++i) same3 = std::ranges::equal(fresh3.syntax(i), d3.syntax(i));
        CHECK(same3);
        {   // read anew after any number of changes: what it would be read fresh, and a line that is as it was is the same line
            const auto as_fresh = [](const Document& d, const std::string& text) {
                const Document f = Document::from(text, d.lang());
                std::set<std::uint32_t> ids;
                if (d.text() != text || d.line_count() != f.line_count()) return false;
                for (int i = 0; i < f.line_count(); ++i)
                    if (!std::ranges::equal(f.syntax(i), d.syntax(i)) || !ids.insert(d.stamp(i).id).second) return false;
                return true;
            };
            const std::vector<std::string> texts = {"", "\n", "one", src, src + "\n", "// first\n" + src, src.substr(0, 4000) + "/*\n" + src.substr(4000),
                                                    src.substr(0, 900) + src.substr(3000), src.substr(src.size() - 500), "int f0() { return 0; } // c\nint f0() { return 0; } // c"};
            for (const auto& from : texts)
                for (const auto& to : texts) {
                    const Document was = Document::from(from, Lang::cpp);
                    CHECK(as_fresh(was.reread(to), to) && as_fresh(was.reread(to).reread(from), from));
                }
            {   // a big one is read in pieces, side by side: comments and strings that go from one into the next, a last line with and without its end
                std::string big;
                while (big.size() < 1'500'000) (big += src) += big.size() / 300'000 % 2 ? "*/ int g;\n" : "/* open \u00e9\n";
                for (const auto& text : {big, big + "\n", big + "R\"(x", std::string(700'000, 'a') + "\n/*\n" + std::string(700'000, '\n')})
                    CHECK(as_fresh(Document::from("", Lang::cpp).reread(text), text));
                const Document plain = Document::from(big, Lang::cpp, true), whole = Document::from(big, Lang::cpp);
                CHECK(plain.external_syntax() && plain.text() == big && plain.syntax(0).empty() && plain.stamp(9000) == whole.stamp(9000));
                const auto some = plain.lexed(120, 30);   // what is asked of it meanwhile
                bool right = some.size() == 30;
                for (int i = 0; right && i < 30; ++i) right = std::ranges::equal(some[static_cast<std::size_t>(i)], whole.syntax(120 + i));
                CHECK(right && plain.lexed(plain.line_count() - 1, 9).size() == 1);
            }
            {   // one that nothing colours: its lines are made where they are looked at, and are the same lines however it is come by
                std::string text;
                for (int i = 0; i < 1000; ++i) text += i % 9 ? "line " + std::to_string(i) + "\n" : "\n";
                Document d = Document::from(text, Lang::plain);
                CHECK(d.line_count() == 1001 && d.line(64) == "line 64" && d.line(63).empty() && as_fresh(d, text));
                const Document was = d;
                for (const int at : {999, 128, 127, 64, 0, 500}) {
                    d = d.apply(replace_range(d, {at, 0}, {at, 0}, "new\n"));
                    std::size_t from = 0;
                    for (int i = 0; i < at; ++i) from = text.find('\n', from) + 1;
                    text.insert(from, "new\n");
                    CHECK(as_fresh(d, text));
                }
                d = d.apply(replace_range(d, {10, 2}, {900, 1}, ""));
                CHECK(d.line_count() == 117 && as_fresh(d, d.text()) && was.line(999).empty() && was.line_count() == 1001);
            }
            const Document down = d0.reread("// first\n" + src), off = d0.reread(src.substr(src.find('\n') + 1));
            CHECK(down.stamp(1) == d0.stamp(0) && down.stamp(302) == d0.stamp(301) && off.stamp(0) == d0.stamp(1) && off.stamp(301) == d0.stamp(302));
            // where the colours are Lisp's: they stay around what changed
            const Document theirs = Document::from("x = handle(1);\ny = \"é\";\nz", Lang::cpp).with_external_syntax()
                .with_syntax(0, {{{0, 1, Syntax::property, 3}, {4, 10, Syntax::function, 5}, {11, 12, Syntax::number}}, {{4, 8, Syntax::string}}});
            const Document then = theirs.reread("x = things2(1);\ny = \"è\";\nz");
            CHECK(std::ranges::equal(then.syntax(0), std::vector<SyntaxSpan>{{0, 1, Syntax::property, 3}, {4, 11, Syntax::function, 5}, {12, 13, Syntax::number}}));
            CHECK(std::ranges::equal(then.syntax(1), theirs.syntax(1)) && then.stamp(0) == (LineStamp{theirs.stamp(0).id, theirs.stamp(0).version + 1}) && then.stamp(2) == theirs.stamp(2));
        }
        {   // a server's colours over the lexer's: the lexer's stay where the server said nothing
            const Document lexed = Document::from("const total = \"a\"; // c\n/* x", Lang::typescript);
            const Document over = lexed.with_syntax_over(0, {{{6, 11, Syntax::function, 7}, {15, 16, Syntax::text, 9}}});
            const auto at = [](const Document& d, std::uint32_t byte) {
                for (const SyntaxSpan& s : d.syntax(0)) if (s.beg <= byte && byte < s.end) return s;
                return SyntaxSpan{};
            };
            CHECK(at(over, 0).syntax == Syntax::keyword && at(over, 0).face == 0 && at(over, 6).syntax == Syntax::function &&
                  at(over, 6).face == 7 && at(over, 10).face == 7 && at(over, 11).face == 0 && at(over, 14).syntax == Syntax::string &&
                  at(over, 14).face == 0 && at(over, 15).syntax == Syntax::string && at(over, 15).face == 9 &&
                  at(over, 16).syntax == Syntax::string && at(over, 16).face == 0 && at(over, 20).syntax == Syntax::comment);
            CHECK(over.stamp(0).version == lexed.stamp(0).version + 1 && over.stamp(1) == lexed.stamp(1) && !over.external_syntax() &&
                  std::ranges::equal(over.with_syntax_over(0, {{}}).syntax(0), lexed.syntax(0)) &&
                  std::ranges::equal(over.apply(replace_range(over, {0, 0}, {0, 0}, " ")).syntax(1), lexed.syntax(1)));
        }
        // elisp: strings across lines, special forms, quoted symbols
        const Document el = Document::from("(defun my/go (x)\n  \"Doc\nstring\"\n  'sym)", Lang::elisp);
        CHECK(el.syntax(0).size() >= 2 && el.syntax(2).front().syntax == Syntax::string);
        {   // the words that differ
            using R = WordDiff::Ranges;
            const auto d = word_diff("return value < low;", "return value <= low;");
            CHECK(d.gone.empty() && (d.come == R{{14, 15}}));
            const auto e = word_diff("a = foo(x, y)", "a = bar(x, z)");
            CHECK((e.gone == R{{4, 7}, {11, 12}}) && (e.come == R{{4, 7}, {11, 12}}));
            const auto f = word_diff("int one two = 3;", "int three four = 3;");
            CHECK((f.gone == R{{4, 11}}) && (f.come == R{{4, 14}}));   // two words and what parts them: one mark
            CHECK(word_diff("alpha beta", "nothing alike here").gone.empty() && word_diff("x", "x").come.empty() && word_diff("", "x").come.empty());
            const std::string big(200000, 'a'), many = [] { std::string s; for (int i = 0; i < 9000; ++i) s += "a "; return s; }();
            CHECK(word_diff(big, big + "b").gone.size() <= 1 && word_diff(many, many + "b").gone.empty());
        }
        {   // a line by itself, as Find in Project shows it
            const auto k = colours_of(Lang::cpp, "return \"a\"; // b");
            CHECK(k.size() >= 3 && k.front().syntax == Syntax::keyword && k.front().end == 6 && k.back().syntax == Syntax::comment);
            CHECK(colours_of(Lang::cpp, " * goes on").front().syntax == Syntax::comment && colours_of(Lang::plain, "int x").empty());
        }
        CHECK(lang_for("CMakeLists.txt") == Lang::cmake && lang_for("x.hpp") == Lang::cpp && lang_for("init.el") == Lang::elisp);
        CHECK(lang_for("k.cu") == Lang::cpp && lang_for("m.ixx") == Lang::cpp && lang_for("a/Jenkinsfile") == Lang::groovy &&
              lang_id(lang_for("a/justfile")) == "just" && lang_for("x.gleam") == Lang::gleam &&
              lang_id(lang_for("x.cabal")) == "cabal" && lang_for("u.network") == Lang::config);
        CHECK(lang_for("A.KT") == Lang::kotlin && lang_id(lang_for("p/go.mod")) == "gomod" && lang_for("x.vue") == Lang::html &&
              lang_for(".gitignore") == Lang::ignore && lang_for("requirements.txt") == Lang::ignore &&
              lang_for("Dockerfile.dev") == Lang::dockerfile && lang_for(".env.local") == Lang::config &&
              lang_for("Makefile") == Lang::makefile && lang_for("notes.txt") == Lang::plain && lang_for("*scratch*") == Lang::elisp &&
              lang_for("a.R") == Lang::r && lang_id(lang_for("a.S")) == "asm");
        CHECK(lang_named("C++") == Lang::cpp && lang_named("python") == Lang::python && lang_named("typescriptreact") == Lang::tsx && lang_for("a.tsx") == Lang::tsx && lang_for("a.jsx") == Lang::tsx &&
              lang_for("a.ts") == Lang::typescript && lang_named("javascript") == Lang::typescript && lang_named("tsx") == Lang::tsx &&
              lang_named("sh") == Lang::shell && lang_named("kt") == Lang::kotlin && lang_named("C#") == Lang::csharp &&
              lang_named("nonsense") == Lang::plain && lang_named("") == Lang::plain);
        CHECK(lang_id(Lang::kotlin) == "kotlin" && lang_id(Lang::code_slash) == "code-slash" && lang_id(Lang::plain).empty());
        const auto has = [](std::string_view of, std::string_view w) { return std::ranges::contains(language_words(of), w); };
        CHECK(has("x.kt", "suspend") && has("kotlin", "suspend") && has("x.sql", "select") && has("x.thrift", "struct") && has("x.feature", "Scenario") && has("x.smk", "rule") && has("Snakefile", "def") && language_words("yarn.lock").empty() &&
              language_words("notes.txt").empty());
    }
    {   // each language by its own words and its own way of writing a comment, a string, a name
        // what WORD is, where it first stands in TEXT read as L
        const auto is = [](Lang l, std::string_view text, std::string_view word) {
            const Document d = Document::from(text, l);
            for (int li = 0; li < d.line_count(); ++li) {
                const auto at = d.line(li).find(word);
                if (at == std::string_view::npos) continue;
                for (const auto& sp : d.syntax(li))
                    if (sp.beg <= at && at < sp.end) return sp.syntax;
                return Syntax::text;
            }
            return Syntax::heading;   // (not there: no check means this)
        };
        const auto K = Syntax::keyword;
        const auto F = Syntax::function;
        const auto T = Syntax::type;
        const auto C = Syntax::comment;
        const auto S = Syntax::string;
        const auto N = Syntax::constant;
        const auto P = Syntax::property;
        const auto X = Syntax::text;
        const std::string_view kt = "suspend fun <T> load(id: Int): T? = null // note\n/* a /* b */ still */ val x = 1";
        CHECK(is(Lang::kotlin, kt, "suspend") == K && is(Lang::kotlin, kt, "load") == F && is(Lang::kotlin, kt, "Int") == T &&
              is(Lang::kotlin, kt, "null") == N && is(Lang::kotlin, kt, "note") == C && is(Lang::kotlin, kt, "still") == C &&
              is(Lang::kotlin, kt, "val") == K);
        const std::string_view java = "@Override public record Point(int x) implements shape {}";
        CHECK(is(Lang::java, java, "@Override") == Syntax::preproc && is(Lang::java, java, "record") == K &&
              is(Lang::java, java, "Point") == T && is(Lang::java, java, "int") == T && is(Lang::java, java, "shape") == T);
        CHECK(is(Lang::swift, "guard let x = y else { return nil }", "guard") == K && is(Lang::swift, "return nil", "nil") == N);
        CHECK(is(Lang::csharp, "#region Tools\nforeach (var x in xs) {}", "#region") == Syntax::preproc &&
              is(Lang::csharp, "foreach (var x in xs) {}", "foreach") == K);
        const std::string_view php = "#[Route('/')]\nfunction go($x) { return $x; } # one\n// two";
        CHECK(is(Lang::php, php, "#[Route") == Syntax::preproc && is(Lang::php, php, "function") == K && is(Lang::php, php, "go") == F &&
              is(Lang::php, php, "$x") == Syntax::builtin && is(Lang::php, php, "one") == C && is(Lang::php, php, "two") == C);
        const std::string_view rb = "def save!(x) = @name.nil? ? :ok : x # note\ndef self.build\nmodule tools";
        CHECK(is(Lang::ruby, rb, "def") == K && is(Lang::ruby, rb, "save!") == F && is(Lang::ruby, rb, "@name") == Syntax::preproc &&
              is(Lang::ruby, rb, ":ok") == N && is(Lang::ruby, rb, "note") == C && is(Lang::ruby, rb, "build") == F &&
              is(Lang::ruby, rb, "tools") == T);
        const std::string_view lua = "local function M.go(a) --[[ in ]] return [[raw]] end -- after\n--[[\nmany\n]] y = nil";
        CHECK(is(Lang::lua, lua, "function") == K && is(Lang::lua, lua, "go") == F && is(Lang::lua, lua, "in") == C &&
              is(Lang::lua, lua, "raw") == S && is(Lang::lua, lua, "after") == C && is(Lang::lua, lua, "many") == C &&
              is(Lang::lua, lua, "nil") == N);
        const std::string_view sql = "select Count(*) FROM t WHERE a = 'x' -- note";
        CHECK(is(Lang::sql, sql, "select") == K && is(Lang::sql, sql, "FROM") == K && is(Lang::sql, sql, "Count") == F &&
              is(Lang::sql, sql, "'x'") == S && is(Lang::sql, sql, "note") == C);
        const std::string_view hs = "foldl' f z xs = x' where {- a {- b -} deep -} n = 'a' -- note";
        CHECK(is(Lang::haskell, hs, "foldl'") == X && is(Lang::haskell, hs, "where") == K && is(Lang::haskell, hs, "deep") == C &&
              is(Lang::haskell, hs, "'a'") == S && is(Lang::haskell, hs, "note") == C);
        const std::string_view ml = "let rec f x' = (* a (* b *) deep *) match x' with 'a' -> \"s\"\ntype shape = Circle";
        CHECK(is(Lang::ocaml, ml, "let") == K && is(Lang::ocaml, ml, "deep") == C && is(Lang::ocaml, ml, "match") == K &&
              is(Lang::ocaml, ml, "'a'") == S && is(Lang::ocaml, ml, "shape") == T);
        const std::string_view clj = "(defn greet [name] (str \"hi \" :kw name)) ; note";
        CHECK(is(Lang::clojure, clj, "defn") == K && is(Lang::clojure, clj, "greet") == F && is(Lang::clojure, clj, "str") == F &&
              is(Lang::clojure, clj, ":kw") == N && is(Lang::clojure, clj, "note") == C);
        const std::string_view ex = "defmodule Foo.Bar do\n  def run(x), do: :ok # note\nend";
        CHECK(is(Lang::elixir, ex, "defmodule") == K && is(Lang::elixir, ex, "Foo") == T && is(Lang::elixir, ex, "run") == F &&
              is(Lang::elixir, ex, ":ok") == N && is(Lang::elixir, ex, "note") == C);
        const std::string_view css = "a:hover {\n  margin-top: 10px; /* note */\n  --gap: 1;\n  display: inline-block;\n}";
        CHECK(is(Lang::css, css, "a:hover") == T && is(Lang::css, css, "margin-top") == P && is(Lang::css, css, "note") == C &&
              is(Lang::css, css, "gap") == P && is(Lang::css, css, "inline-block") == N);
        CHECK(is(Lang::css, "background: url(http://x.y/z.png);", "x.y") != C && is(Lang::scss, "$gap: 1; // note", "note") == C);
        const std::string_view rule = "nav:hover { margin-top: 4px; color: #fab387; } #main { top: 0 }";
        CHECK(is(Lang::css, rule, "nav") == T && is(Lang::css, rule, "margin-top") == P && is(Lang::css, rule, "#fab387") == Syntax::number);
        const std::string_view html = "<div class=\"a\" @click=\"go\">x &amp; y <!-- note\nmore --></div>\n<img\n  src='b'>";
        CHECK(is(Lang::html, html, "div") == K && is(Lang::html, html, "class") == P && is(Lang::html, html, "\"a\"") == S &&
              is(Lang::html, html, "@click") == P && is(Lang::html, html, "x ") == X && is(Lang::html, html, "&amp;") == N &&
              is(Lang::html, html, "note") == C && is(Lang::html, html, "more") == C && is(Lang::html, html, "/div") == Syntax::punct &&
              is(Lang::html, html, "src") == P && is(Lang::html, html, "'b'") == S);
        const std::string_view nix = "x = ''\n  if then\n''; y = null; # note";
        CHECK(is(Lang::nix, nix, "if then") == S && is(Lang::nix, nix, "null") == N && is(Lang::nix, nix, "note") == C);
        // Perl's documentation runs from a line that begins =word to the line that begins =cut; an = elsewhere is no such thing
        const std::string_view pod = "my $x = 1;\n=head1 NAME\n\nsub hidden {}\n=cut\nsub shown { return $y =~ s/a/b/; }\n$z =pod;";
        CHECK(is(Lang::perl, pod, "my") == K && is(Lang::perl, pod, "NAME") == C && is(Lang::perl, pod, "hidden") == C &&
              is(Lang::perl, pod, "=cut") == C && is(Lang::perl, pod, "shown") == F && is(Lang::perl, pod, "return") == K &&
              is(Lang::perl, pod, "pod") != C);
        const std::string_view raku = "=begin pod\nwords\n=end pod\nmulti sub my-name($x) { say $x } # note";
        CHECK(lang_for("a.raku") == Lang::raku && lang_for("a.pl") == Lang::perl && lang_named("raku") == Lang::raku &&
              is(Lang::raku, raku, "words") == C && is(Lang::raku, raku, "multi") == K && is(Lang::raku, raku, "my-name") == F &&
              is(Lang::raku, raku, "note") == C);
        // where a function stands before its argument, a name before a bracket is no call: Just (x) is the constructor it looks like
        const std::string_view jux = "module Main (run) where\nrun x = Just (go x) <> wrap(x)";
        CHECK(is(Lang::haskell, jux, "Main") == T && is(Lang::haskell, jux, "Just") == T && is(Lang::haskell, jux, "go") == X &&
              is(Lang::haskell, jux, "wrap") == F && is(Lang::ocaml, "let y = Some (f x)", "Some") == T &&
              is(Lang::kotlin, "val y = Some (x)", "Some") == F);
        const std::string_view zig = "const s =\n    \\\\one \"two\" // three\n    ;\nconst c = '\\\\'; // four";
        CHECK(is(Lang::zig, zig, "one") == S && is(Lang::zig, zig, "three") == S && is(Lang::zig, zig, "const c") == K &&
              is(Lang::zig, zig, "four") == C);
        // CMake's bracket comment takes lines; a file's name in a file of commands is no member of anything
        const std::string_view cm = "#[[ one\ntwo ]] add_executable(app main.cpp) # three\n# four";
        CHECK(is(Lang::cmake, cm, "one") == C && is(Lang::cmake, cm, "two") == C && is(Lang::cmake, cm, "add_executable") == F &&
              is(Lang::cmake, cm, "cpp") == X && is(Lang::cmake, cm, "three") == C && is(Lang::cmake, cm, "four") == C &&
              is(Lang::shell, "tar xf a.tgz", "tgz") == X && is(Lang::dockerfile, "COPY a.txt /b", "txt") == X &&
              is(Lang::makefile, "app: main.o", "o") == X && is(Lang::cpp, "x = a.size;", "size") == P);
        CHECK(is(Lang::toml, "[[bin]]\nname = 1", "]]") == T && is(Lang::toml, "[a.b]\nname = 1", "a.b") == T &&
              is(Lang::toml, "[[bin]]\nname = 1", "name") == P);
        // D's second comment nests, over lines; Rust's raw string ends at its own count of #, lines later
        const std::string_view dl = "/+ one /+ two +/\nthree +/ int x; /* four */ auto y = 1 + 2;";
        CHECK(is(Lang::d, dl, "one") == C && is(Lang::d, dl, "three") == C && is(Lang::d, dl, "int") == T && is(Lang::d, dl, "four") == C &&
              is(Lang::d, dl, "auto") == K);
        const std::string_view raw = "let s = r#\"one \"two\"\nthree // four\"# + br\"five\"; // six\nlet r = 1;";
        CHECK(is(Lang::rust, raw, "one") == S && is(Lang::rust, raw, "two") == S && is(Lang::rust, raw, "four") == S &&
              is(Lang::rust, raw, "five") == S && is(Lang::rust, raw, "six") == C && is(Lang::rust, raw, "let r") == K &&
              is(Lang::rust, "let r#type = return_it(r);", "return_it") == F);
        // the name a keyword introduces is what it says, whatever follows it
        CHECK(is(Lang::go, "type shape struct {", "shape") == T && is(Lang::go, "func (r *ring) area(x int) int {", "area") == F &&
              is(Lang::go, "func (r *ring) area(x int) int {", "ring") == X && is(Lang::python, "class point(base):", "point") == T &&
              is(Lang::typescript, "function pick<T>(x: T) {}", "pick") == F && is(Lang::typescript, "f(function (x) {})", "x") == X &&
              is(Lang::cpp, "struct point { int x; };", "point") == T && is(Lang::c, "enum color c = red;", "color") == T &&
              is(Lang::lean, "theorem add_zero (n : Nat) : n + 0 = n", "add_zero") == F);
        // a rule's selector, in its parts; a value of many lines is no selector
        const std::string_view sel = ".card > a:hover::after,\n#main.wide:not(.x) {\n  transition: color 1s,\n    margin 2s;\n}";
        CHECK(is(Lang::css, sel, ".card") == T && is(Lang::css, sel, ":hover") == K && is(Lang::css, sel, "::after") == K &&
              is(Lang::css, sel, "#main") == N && is(Lang::css, sel, ".wide") == T && is(Lang::css, sel, ":not") == K &&
              is(Lang::css, sel, ".x") == T && is(Lang::css, sel, "transition") == P && is(Lang::scss, "&.on { top: .5em }", ".on") == T);
        const std::string_view nest = "@media (min-width: 600px) { .card > a:hover { color: #fab387; top: 0 } #main { width: calc(#{$w} + 1px) } }";
        CHECK(is(Lang::scss, nest, ".card") == T && is(Lang::scss, nest, ":hover") == K && is(Lang::scss, nest, "color") == P &&
              is(Lang::scss, nest, "#fab387") == Syntax::number && is(Lang::scss, nest, "top") == P && is(Lang::scss, nest, "#main") == N &&
              is(Lang::scss, nest, "width: calc") == P && is(Lang::scss, nest, "min-width") == X && is(Lang::css, "  color: red", "color") == P);
        const std::string_view mk = "app: main.o\n\t$(CC) -o $@ $^ $(shell ls)";
        CHECK(is(Lang::makefile, mk, "$(CC)") == Syntax::builtin && is(Lang::makefile, mk, "CC") == Syntax::builtin &&
              is(Lang::makefile, mk, "$@") == Syntax::builtin && is(Lang::makefile, mk, "^") == Syntax::builtin &&
              is(Lang::makefile, mk, "shell") != Syntax::builtin);
        const std::string_view typ = "= A Title\n#let f(x) = x + 1 // note\nsome #emph[text] a = b";
        CHECK(is(Lang::typst, typ, "Title") == Syntax::heading && is(Lang::typst, typ, "#let") == Syntax::preproc &&
              is(Lang::typst, typ, "note") == C && is(Lang::typst, typ, "#emph") == Syntax::preproc && is(Lang::typst, typ, "b") == X);
        CHECK(is(Lang::lisp, "(let ((x 1)) (car x))", "x") == X && is(Lang::lisp, "(let ((x 1)) (car x))", "car") == F &&
              is(Lang::fish, "set -l x (math 1 + 2)", "x") == X && is(Lang::shell, "greet() { echo hi; }", "greet") == F);
        // a heredoc is a string to the line that is its terminator, and no further
        const std::string_view sh = "cat <<EOF # note\nif $x then\n  EOF\nEOF\nfi; cat <<-'END'\n\tbody\n\tEND\ndone";
        CHECK(is(Lang::shell, sh, "EOF") == S && is(Lang::shell, sh, "note") == C && is(Lang::shell, sh, "if $x") == S &&
              is(Lang::shell, sh, "  EOF") == S && is(Lang::shell, sh, "fi;") == K && is(Lang::shell, sh, "body") == S &&
              is(Lang::shell, sh, "done") == K && is(Lang::shell, "cat <<< word\nfor x", "for") == K &&
              is(Lang::shell, "x=$((1<<2)); y=$(( x << y ))\nfor x", "for") == K);
        const std::string_view phph = "$a = <<<EOT\n  if x\n  EOT;\nreturn 1 << 2;\nwhile";
        CHECK(is(Lang::php, phph, "if") == S && is(Lang::php, phph, "return") == K && is(Lang::php, phph, "while") == K);
        const std::string_view rbh = "x = <<~SQL\n  select if\n  SQL\nclass << self\ndef f; a <<b; end\nwhile";
        CHECK(is(Lang::ruby, rbh, "if") == S && is(Lang::ruby, rbh, "class") == K && is(Lang::ruby, rbh, "def") == K &&
              is(Lang::ruby, rbh, "while") == K);
        // a literal of words, a regular expression: where a value could begin (after a value they divide)
        const std::string_view rbl = "names = %w[if else] + %i[a b]; r = 5 % w; t = %(a \"q\" b)\nX = %w[\n  unless [x]\n]\nreturn";
        CHECK(is(Lang::ruby, rbl, "if") == S && is(Lang::ruby, rbl, "% w") != S && is(Lang::ruby, rbl, "q") == S &&
              is(Lang::ruby, rbl, "unless") == S && is(Lang::ruby, rbl, "return") == K);
        const std::string_view rbr = "if line =~ /^#\\s*\"(\\w+)\"/i then half = n / 2 / 3 end; puts /x y/";
        CHECK(is(Lang::ruby, rbr, "#") == S && is(Lang::ruby, rbr, "then") == K && is(Lang::ruby, rbr, "/ 3") != S &&
              is(Lang::ruby, rbr, "end") == K && is(Lang::ruby, rbr, "x y") == S);
        const std::string_view js = "const t = s.replace(/\"/g, '') + other, re = /[/\"]+/, half = a / 2 / b; // c";
        CHECK(is(Lang::typescript, js, "/\"/g") == S && is(Lang::typescript, js, "other") == X && is(Lang::typescript, js, "[/") == S &&
              is(Lang::typescript, js, "half") == X && is(Lang::typescript, js, "/ b") != S && is(Lang::typescript, js, "c") == K &&
              is(Lang::typescript, js, "// c") == C &&
              is(Lang::typescript, "const el = <b>x</b>; let next = <i>/</i>", "let") == K);
        const std::string_view pl = "my @a = qw(if else); $s =~ s/unless/until/g; my $h = $x{s}; my $t = q{while (1)}; tr/a-z/A-Z/;\n"
                                    "my @p = split /,for/, $line / 2;\nprint <<\"END\";\nforeach\nEND\nreturn";
        CHECK(is(Lang::perl, pl, "if") == S && is(Lang::perl, pl, "unless") == S && is(Lang::perl, pl, "until") == S &&
              is(Lang::perl, pl, "my $h") == K && is(Lang::perl, pl, "while") == S && is(Lang::perl, pl, "a-z") == S &&
              is(Lang::perl, pl, "for") == S && is(Lang::perl, pl, "/ 2") != S && is(Lang::perl, pl, "foreach") == S &&
              is(Lang::perl, pl, "return") == K);
        const std::string_view exs = "x = ~r/if\\d+/i; y = ~w[else end]a; z = ~s(a \"do\" b)\n~S\"\"\"\ndef g\n\"\"\"\ndefp f, do: 1";
        CHECK(is(Lang::elixir, exs, "if") == S && is(Lang::elixir, exs, "else") == S && is(Lang::elixir, exs, "do") == S &&
              is(Lang::elixir, exs, "def g") == S && is(Lang::elixir, exs, "defp") == K);
        const std::string_view rawc = "auto s = R\"sql(select \"x\" )\" from)sql\"; int after;\nauto t = u8R\"(\nint inside;\n)\"; int outside;";
        CHECK(is(Lang::cpp, rawc, "from") == S && is(Lang::cpp, rawc, "after") == X && is(Lang::cpp, rawc, "int inside") == S &&
              is(Lang::cpp, rawc, "int outside") == T);
        // a style sheet and a script in a page are read as what they are, to their closing tag
        const std::string_view page = "<style>\na:hover { color: red; } /* note */\n</style>\n<script lang=\"ts\">\n"
                                      "const x: number = `a\n</b>` + 1; // c </script><p class=\"k\">if</p>\n"
                                      "<script type=\"application/json\">{\"key\": true}</script><br/><script src=\"x.js\" />\nwhile";
        CHECK(is(Lang::html, page, "style") == K && is(Lang::html, page, "hover") == K && is(Lang::html, page, "color") == P &&
              is(Lang::html, page, "note") == C && is(Lang::html, page, "const") == K && is(Lang::html, page, "number") == T &&
              is(Lang::html, page, "</b>") == S && is(Lang::html, page, "// c") == C && is(Lang::html, page, "p class") == K &&
              is(Lang::html, page, "class") == P && is(Lang::html, page, "if") == X && is(Lang::html, page, "\"key\"") == P &&
              is(Lang::html, page, "true") == N && is(Lang::html, page, "while") == X &&
              is(Lang::xml, "<script>\nconst x = 1\n</script>", "const") == X);
        // the code in a fence is read as the language the fence names
        const std::string_view md = "# T\n```cpp\nint x = 1; // c\n# not a heading\n```\n# U\n~~~ {.python}\ndef f(): # d\n```\n~~~\n"
                                    "```nonsense\nwhile\n```\n# V";
        CHECK(is(Lang::markdown, md, "# T") == Syntax::heading && is(Lang::markdown, md, "int") == T && is(Lang::markdown, md, "// c") == C &&
              is(Lang::markdown, md, "# not") == Syntax::preproc && is(Lang::markdown, md, "# U") == Syntax::heading &&
              is(Lang::markdown, md, "def") == K && is(Lang::markdown, md, "# d") == C && is(Lang::markdown, md, "while") == S &&
              is(Lang::markdown, md, "# V") == Syntax::heading);
        // what a string holds that is code: "${x}", "#{x}", "\(x)", f"{x}", $"{x}", a template over lines
        const std::string_view ktl = "val s = \"sum ${a + sum(b)} of $name\"\nval t = \"\"\"\n  if ${x.size} then\n\"\"\"\nwhile";
        CHECK(is(Lang::kotlin, ktl, "sum") == S && is(Lang::kotlin, ktl, "a +") == X && is(Lang::kotlin, ktl, "sum(") == F &&
              is(Lang::kotlin, ktl, "$name") == Syntax::builtin && is(Lang::kotlin, ktl, "if") == S && is(Lang::kotlin, ktl, "size") == P &&
              is(Lang::kotlin, ktl, "then") == S && is(Lang::kotlin, ktl, "while") == K);
        const std::string_view rbi = "x = \"a #{h[\"k\"] + cnt} b\"\ny = <<~EOS\n  total #{qty} unless\nEOS\nputs 'c #{no}'\nwhile";
        CHECK(is(Lang::ruby, rbi, "k") == S && is(Lang::ruby, rbi, "cnt") == X && is(Lang::ruby, rbi, " b") == S &&
              is(Lang::ruby, rbi, "qty") == X && is(Lang::ruby, rbi, "unless") == S && is(Lang::ruby, rbi, "no") == S &&
              is(Lang::ruby, rbi, "while") == K);
        CHECK(is(Lang::swift, "let s = \"a \\(b + 1) c\"", "b") == X && is(Lang::swift, "let s = \"a \\(b + 1) c\"", " c") == S);
        const std::string_view phpi = "$s = \"a {$obj->name} and $who b\";\n$t = 'c $not';";
        CHECK(is(Lang::php, phpi, "$obj") == Syntax::builtin && is(Lang::php, phpi, "name") == P && is(Lang::php, phpi, "and") == S &&
              is(Lang::php, phpi, "$who") == Syntax::builtin && is(Lang::php, phpi, " b") == S && is(Lang::php, phpi, "$not") == S);
        const std::string_view pyf = "x = rb'if' + f\"{name} for {{k}}\"\ns = f'''\n  {total} while\n'''\nreturn";
        CHECK(is(Lang::python, pyf, "rb") == S && is(Lang::python, pyf, "if") == S && is(Lang::python, pyf, "name") == X &&
              is(Lang::python, pyf, "for") == S && is(Lang::python, pyf, "k") == S && is(Lang::python, pyf, "total") == X &&
              is(Lang::python, pyf, "while") == S && is(Lang::python, pyf, "return") == K);
        const std::string_view csi = "var s = $\"a {b.Length} c\" + @\"C:\\dir\\\" + d;";
        CHECK(is(Lang::csharp, csi, "b.") == X && is(Lang::csharp, csi, "Length") == P && is(Lang::csharp, csi, " c") == S &&
              is(Lang::csharp, csi, "$") == S && is(Lang::csharp, csi, "dir") == S && is(Lang::csharp, csi, "d;") == X);
        const std::string_view nixi = "x = ''\n  echo ${zed.out}/bin if\n'';\ny = \"a ${zed}\";\nwith";
        CHECK(is(Lang::nix, nixi, "echo") == S && is(Lang::nix, nixi, "zed") == X && is(Lang::nix, nixi, "if") == S &&
              is(Lang::nix, nixi, "a ") == S && is(Lang::nix, nixi, "with") == K);
        const std::string_view sci = "val a = s\"sum ${x + 1} of $name\"; val b = \"plain $not ${no}\"; val c = raw\"\"\"\n  if $who\n\"\"\"";
        CHECK(is(Lang::scala, sci, "sum") == S && is(Lang::scala, sci, "x +") == X && is(Lang::scala, sci, "$name") == Syntax::builtin &&
              is(Lang::scala, sci, "$not") == S && is(Lang::scala, sci, "no}") == S && is(Lang::scala, sci, "if") == S &&
              is(Lang::scala, sci, "$who") == Syntax::builtin && is(Lang::scala, sci, "val c") == K);
        // a string that says it is as written holds no code; one that says it holds code does
        const std::string_view drt = "var t = r'raw $no \\' + other; var u = 'a $yes';";
        CHECK(is(Lang::dart, drt, "$no") == S && is(Lang::dart, drt, "other") == X && is(Lang::dart, drt, "$yes") == Syntax::builtin);
        const std::string_view swr = "let t = #\"raw \\(no) \"q\" \"# + other; let m = ##\"\"\"\n if \"\"\"# while\n\"\"\"## + last";
        CHECK(is(Lang::swift, swr, "no") == S && is(Lang::swift, swr, "q") == S && is(Lang::swift, swr, "other") == X &&
              is(Lang::swift, swr, "if") == S && is(Lang::swift, swr, "while") == S && is(Lang::swift, swr, "last") == X);
        const std::string_view nixe = "y = ''\n  f ''${no} ''' g\n''; z = 1;";
        CHECK(is(Lang::nix, nixe, "no") == S && is(Lang::nix, nixe, "g") == S && is(Lang::nix, nixe, "z") == X &&
              is(Lang::nix, nixe, "1") == Syntax::number);
        const std::string_view csv = "var s = @\"a \"\"if\"\" c\" + d; var t = $@\"x \"\"for\"\" {y}\" + e;";
        CHECK(is(Lang::csharp, csv, "if") == S && is(Lang::csharp, csv, " c") == S && is(Lang::csharp, csv, "d;") == X &&
              is(Lang::csharp, csv, "for") == S && is(Lang::csharp, csv, "y}") == X && is(Lang::csharp, csv, "e;") == X);
        const std::string_view lni = "#eval \"s {no}\" ++ s!\"a {yes + 1} b\" ++ rest";
        CHECK(is(Lang::lean, lni, "no") == S && is(Lang::lean, lni, "yes") == X && is(Lang::lean, lni, " b") == S &&
              is(Lang::lean, lni, "rest") == X);
        CHECK(is(Lang::typescript, "f({...rest, a: b.c})", "rest") == X && is(Lang::typescript, "f({...rest, a: b.c})", "c}") == P &&
              is(Lang::rust, "for i in 0..len {}", "len") == X);
        const std::string_view tpl = "const t = `a ${n + 1}\n  b ${f(`c ${d}`)} e`; return";
        CHECK(is(Lang::typescript, tpl, "a ") == S && is(Lang::typescript, tpl, "n +") == X && is(Lang::typescript, tpl, "b ") == S &&
              is(Lang::typescript, tpl, "f(") == F && is(Lang::typescript, tpl, "c ") == S && is(Lang::typescript, tpl, "d}") == X &&
              is(Lang::typescript, tpl, " e") == S && is(Lang::typescript, tpl, "return") == K);
        // Lua's long brackets close at their own level
        const std::string_view lul = "local s = [==[\nif ]] x\n]==] local t = 1 --[=[ while\n]] ]=] return";
        CHECK(is(Lang::lua, lul, "if") == S && is(Lang::lua, lul, "local t") == K && is(Lang::lua, lul, "while") == C &&
              is(Lang::lua, lul, "return") == K);
        // JSX: an element's attributes, its text, its {code}; a generic is no element
        const std::string_view jsx = "export const A = ({n}: P) => (\n  <div className=\"c\" onClick={() => go(n)}>\n"
                                     "    it's for {n} <b>while</b> /x/\n  </div>\n);\nconst f = <T,>(v: T) => v; if (n < 1) return";
        CHECK(is(Lang::tsx, jsx, "div") == K && is(Lang::tsx, jsx, "className") == P && is(Lang::tsx, jsx, "\"c\"") == S &&
              is(Lang::tsx, jsx, "go") == F && is(Lang::tsx, jsx, "it's") == X && is(Lang::tsx, jsx, "for") == X &&
              is(Lang::tsx, jsx, "while") == X && is(Lang::tsx, jsx, "/x/") == X && is(Lang::tsx, jsx, "const f") == K &&
              is(Lang::tsx, jsx, "if") == K && is(Lang::tsx, jsx, "return") == K);
        const std::string_view jl = "function f!(x)::Int #= a #= b =# deep =# return x' end\ny = :sym; r = a[1:n]";
        CHECK(is(Lang::julia, jl, "function") == K && is(Lang::julia, jl, "f!") == F && is(Lang::julia, jl, "deep") == C &&
              is(Lang::julia, jl, "return") == K && is(Lang::julia, jl, ":sym") == N && is(Lang::julia, jl, ":n") != N);
        const std::string_view ps = "Function Get-Thing { Param($x) <# note #> }";
        CHECK(is(Lang::powershell, ps, "Function") == K && is(Lang::powershell, ps, "Get-Thing") == F &&
              is(Lang::powershell, ps, "$x") == Syntax::builtin && is(Lang::powershell, ps, "note") == C);
        const std::string_view tex = "\\section{A} 50\\% done % note";
        CHECK(is(Lang::tex, tex, "\\section") == K && is(Lang::tex, tex, "done") == X && is(Lang::tex, tex, "note") == C);
        CHECK(is(Lang::ignore, "data/ # note\nbuild#x", "data") == X && is(Lang::ignore, "data/ # note", "note") == C &&
              is(Lang::ignore, "build#x", "#x") == X);
        // a # is a comment's where a word could begin: not a colour's, nor a URL's
        CHECK(is(Lang::config, "color=#fff", "#fff") != C && is(Lang::yaml, "url: http://x/#top", "#top") != C &&
              is(Lang::yaml, "a: 1 # note", "note") == C && is(Lang::python, "x = f(1)# note", "note") == C &&
              is(Lang::shell, "echo $# # note", "$#") == Syntax::builtin && is(Lang::shell, "echo $# # note", "note") == C);
        // a language with no table of its own: the words most share, and the name a def gives
        CHECK(is(Lang::code_slash, "struct point { } // note", "point") == T && is(Lang::code_slash, "struct point { } // note", "note") == C &&
              is(Lang::code_hash, "proc main =", "main") == F);
        // and one of the rest its own: "is" and "do" are words of Gherkin's text, not of its grammar
        CHECK(is(lang_named("gherkin"), "Scenario: it is what I do", "Scenario") == K && is(lang_named("gherkin"), "Scenario: it is what I do", "is") != K &&
              is(lang_named("gherkin"), "Feature: Todo List", "List") != T &&
              is(lang_named("thrift"), "struct A { 1: i32 b } // note", "i32") == T && is(lang_named("verilog"), "assign a = 8'hff; wire b;", "wire") != Syntax::string);
        CHECK(is(Lang::erlang, "go(X) -> ok. % note", "note") == C && is(Lang::zig, "const x = @import(\"std\");", "@import") == Syntax::preproc &&
              is(Lang::hcl, "resource \"a\" \"b\" { count = 1 } // note", "note") == C && is(Lang::hcl, "x = 1 # note", "note") == C &&
              is(Lang::nim, "proc run*(x: int) #[ a #[ b ]# deep ]#", "run") == F && is(Lang::nim, "proc run*(x: int) #[ a #[ b ]# deep ]#", "deep") == C &&
              is(Lang::ada, "Procedure Main is X'Length -- note", "Main") == F && is(Lang::ada, "Procedure Main is X'Length -- note", "note") == C &&
              is(Lang::lisp, "(define (area r) (* pi r)) ; note", "area") == F && is(Lang::graphql, "type Query { user(id: ID!): User }", "Query") == T &&
              is(Lang::proto, "message point { int32 x = 1; }", "point") == T && is(Lang::proto, "message point { int32 x = 1; }", "int32") == T);
        // every language's table is there, and what an edit relexes is what lexing afresh gives
        for (int l = static_cast<int>(Lang::java); l <= static_cast<int>(Lang::ignore); ++l) {
            const std::string src = "a /* b\n(* c {- d\n--[[ e #= f\n<!-- g ''\nh */ *) -} ]] =# --> ''\nclass k \"s\" 'c' 1.5 x' :y @z $w";
            const Document d = Document::from(src, static_cast<Lang>(l));
            const Document e = d.apply(replace_range(d, {0, 0}, {0, 1}, "q"));
            const Document fresh = Document::from(e.text(), static_cast<Lang>(l));
            bool same = e.line_count() == fresh.line_count();
            for (int i = 0; same && i < fresh.line_count(); ++i) same = std::ranges::equal(fresh.syntax(i), e.syntax(i));
            CHECK(same && !lang_id(static_cast<Lang>(l)).empty());
        }
    }
    {   // overlays: per-line lookup, ruler density, and edits that move lines without touching every entry
        std::vector<Overlay> v;
        for (int li = 0; li < 1000; li += 2) v.push_back({li, 3, li, 8, OverlayKind::search});
        v.push_back({500, 0, 502, 4, OverlayKind::error});   // spans three lines
        const Overlays o(std::move(v));
        std::vector<OverlayOnLine> on;
        o.on(10, on);
        CHECK(on.size() == 1 && on[0].beg == 3 && on[0].end == 8);
        o.on(11, on);
        CHECK(on.empty());
        o.on(501, on);
        CHECK(on.size() == 1 && on[0].kind == OverlayKind::error && on[0].beg == 0);
        o.on(502, on);
        CHECK(on.size() == 2 && on[0].end == 4);
        std::vector<Overlays::Bucket> ticks;
        o.density(1000, 10, ticks);
        CHECK(ticks.size() == 10 && ticks[0].search == 50 && ticks[5].problems == 1 && ticks[5].worst == OverlayKind::error);
        // Enter on line 10: line 10 is rewritten (its match dropped), everything below moves down one
        const Overlays o2 = o.edited(10, 0, 1);
        o2.on(10, on);
        CHECK(on.empty());
        o2.on(13, on);
        CHECK(on.size() == 1);   // was line 12
        o2.on(12, on);
        CHECK(on.empty());
        o.on(12, on);
        CHECK(on.size() == 1);   // the old version is untouched
        CHECK(o2.size() == o.size() - 1);
        // many edits compact; lookups stay right
        Overlays o3 = o;
        for (int k = 0; k < 100; ++k) o3 = o3.edited(999, 0, 1);   // lines added at the end: nothing moves
        o3.on(500, on);
        CHECK(on.size() == 2);
        Overlays o4 = o;
        for (int k = 0; k < 40; ++k) o4 = o4.edited(1, 0, 1);   // 40 lines opened near the top
        o4.on(40 + 600, on);
        CHECK(on.size() == 1 && on[0].beg == 3);   // was line 600
        CHECK(o4.all().size() == o.size() && o4.all().back().beg_line == 998 + 40);   // line 1 held nothing
        // the ruler through random edits equals counting the materialized overlays by hand
        bool dens_ok = true;
        unsigned seed = 12345;
        const auto rnd = [&](int n) { seed = seed * 1103515245u + 12345u; return static_cast<int>((seed >> 8) % static_cast<unsigned>(n)); };
        Overlays r = o;
        int lines = 1000;
        for (int step = 0; step < 120 && dens_ok; ++step) {
            const int first = rnd(lines), removed = std::min(rnd(4), lines - 1 - first), added = rnd(4);
            r = r.edited(first, removed, added - removed);
            lines += added - removed;
            std::vector<Overlays::Bucket> got, want(37);
            r.density(lines, 37, got);
            for (const auto& ov : r.all())
                if (ov.kind == OverlayKind::search)
                    ++want[static_cast<std::size_t>(std::clamp(static_cast<long long>(ov.beg_line) * 37 / lines, 0LL, 36LL))].search;
            for (std::size_t b = 0; b < 37; ++b) dens_ok = dens_ok && got[b].search == want[b].search;
        }
        CHECK(dens_ok);
    }
    {   // line scroll: exact at any file length, clamps at both ends, round-trips the thumb
        LineScroll s;
        s.by(30.0f, 20.0f, 100);
        CHECK(s.top == 1 && std::abs(s.frac - 10.0f) < 1e-4f);
        s.by(-15.0f, 20.0f, 100);
        CHECK(s.top == 0 && std::abs(s.frac - 15.0f) < 1e-4f);
        s.by(-100.0f, 20.0f, 100);
        CHECK(s.top == 0 && s.frac == 0);
        s.by(1e9f, 20.0f, 100);
        CHECK(s.top == LineScroll::last_top(100) && s.frac == 0);
        // ten million lines, deep in: a 0.3 px trackpad step is kept exactly, rows sit at small y
        LineScroll big;
        big.to(9'000'000, 10'000'000);
        for (int i = 0; i < 10; ++i) big.by(0.3f, 21.7f, 10'000'000);
        CHECK(big.top == 9'000'000 && std::abs(big.frac - 3.0f) < 1e-3f);
        CHECK(std::abs(big.y_of(9'000'001, 21.7f) - 18.7f) < 1e-3f && big.line_at(19.0f, 21.7f) == 9'000'001);
        const auto back = LineScroll::at_progress(big.progress(10'000'000, 21.7f), 10'000'000, 21.7f);
        CHECK(back.top == big.top && std::abs(back.frac - big.frac) < 0.5f);
        CHECK(big.visible(100.0f, 21.7f) == 5);
        // following point: a step off the edge scrolls by the step, a jump lands in the middle
        LineScroll f;
        f.to(100, 1000);
        f.reveal(140, 40, 1000);   // one past the last row: three lines of context under it
        CHECK(f.top == 104);
        f.reveal(102, 40, 1000);   // inside the top margin
        CHECK(f.top == 99);
        f.reveal(600, 40, 1000);   // far away
        CHECK(f.top == 580);
        f.reveal(628, 40, 1000, true);   // (a search's match:) out of view at all
        CHECK(f.top == 608);
        f.reveal(630, 40, 1000, true);   // in view: the view stays
        CHECK(f.top == 608);
        f.reveal(999, 40, 1000);
        CHECK(f.top == 979);
    }
    {   // bracket levels: a bracket and the one that closes it share a level; strings and comments are text
        using eemacs::core::BracketAt;
        using eemacs::core::Syntax;
        const std::string_view line = "f(a[1], \"(\") { // )";
        const std::vector<eemacs::core::SyntaxSpan> spans{{8, 11, Syntax::string}, {15, 19, Syntax::comment}};
        std::vector<BracketAt> at;
        CHECK(eemacs::core::bracket_levels(line, spans, 2, &at) == 3);
        CHECK((at == std::vector<BracketAt>{{1, 2}, {3, 3}, {5, 3}, {11, 2}, {13, 2}}));
        CHECK(eemacs::core::bracket_net(line, spans) == 1);
        at.clear();
        CHECK(eemacs::core::bracket_levels(")]", {}, 0, &at) == 0);   // nothing to close: stays at the outermost
        CHECK((at == std::vector<BracketAt>{{0, 0}, {1, 0}}));
    }
}

void test_keys() {
    std::printf("keys: Emacs notation in Mac / PC styles\n");
    CHECK(pretty_keys("C-x C-f", KeyStyle::mac) == "\u2303X \u2303F");
    CHECK(pretty_keys("C-x C-f", KeyStyle::pc) == "Ctrl+X, Ctrl+F");
    CHECK(pretty_keys("C-x o", KeyStyle::pc) == "Ctrl+X, o");   // bare letters stay lowercase
    CHECK(pretty_keys("M-x", KeyStyle::pc) == "Alt+X");
    CHECK(pretty_keys("M-w", KeyStyle::emacs) == "M-w");
    const Naming mac_gui = naming(Profile::beginner, true, true);
    const Naming tui = naming(Profile::beginner, false, false);
    const Naming emacs = naming(Profile::emacs, true, true);
    CHECK(keys_for(mac_gui, Command::save_buffer) == "\u2318S");
    CHECK(keys_for(tui, Command::save_buffer) == "Ctrl+X, Ctrl+S");
    CHECK(keys_for(emacs, Command::save_buffer) == "C-x C-s");
    Naming pc_zed = naming(Profile::beginner, false, true);
    pc_zed.zed_keys = true;   // the GUI editor: eemacs-zed-mode puts Zed's keys on Ctrl
    CHECK(keys_for(pc_zed, Command::save_buffer) == "Ctrl+S");
    CHECK(keys_for(pc_zed, Command::execute_command) == "Ctrl+Shift+P");
    CHECK(keys_for(pc_zed, Command::split_right) == "Ctrl+\\");
    CHECK(accelerator(mac_gui, 's', false) == Command::save_buffer);
    CHECK(accelerator(mac_gui, 'p', true) == Command::execute_command);
    CHECK(accelerator(mac_gui, 'p', false) == Command::quick_open);
    CHECK(!accelerator(tui, 's', false));
    CHECK(!accelerator(emacs, 's', false));
}

void test_search() {
    std::printf("search: beginners find by title, symbol or summary\n");
    const Naming easy = naming(Profile::beginner, false, false);
    auto r = search_commands(easy, "split-window-right");
    CHECK(r.size() == 1 && r[0].text == "Split Right" && r[0].group == std::string("PANES"));
    r = search_commands(easy, "side by side");
    CHECK(!r.empty() && r[0].id == Command::split_right);
    r = search_commands(naming(Profile::emacs, false, false), "split-window-right");
    CHECK(r.size() == 1 && r[0].text == "split-window-right" && !r[0].group);
    CHECK(orderless("split-window-right", "win rig").has_value());
    CHECK(!orderless("save-buffer", "split").has_value());
}

void test_fuzzy() {
    std::printf("fuzzy: in-order letters, word starts and runs score higher\n");
    const auto m = fuzzy("text_area.cpp", "tac");
    CHECK(m && m->matches == std::vector<int>({0, 5, 10}));
    CHECK(!fuzzy("text_area.cpp", "zz"));
    CHECK(fuzzy("text_area.cpp", "") && fuzzy("text_area.cpp", "")->matches.empty());
    CHECK(fuzzy("TextArea", "ta")->matches == std::vector<int>({0, 4}));   // camelCase humps
    // "ta" means text_area more than it means tab_bar (two word starts beat one)
    CHECK(fuzzy("text_area.cpp", "ta")->score > fuzzy("tab_bar.cpp", "ta")->score);
    // a run beats scattered letters
    CHECK(fuzzy("frame.cpp", "fram")->score > fuzzy("fxrxaxm.cpp", "fram")->score);

    // Quick Open over the sample project: "tac" is exactly text_area.cpp
    const auto r = search_files(sample_project(), "tac");
    CHECK(r.size() == 1 && r[0].file.name == "text_area.cpp" && r[0].file.dir == "gui/src/text_area");
    CHECK(search_files(sample_project(), "zzzq").empty());
    CHECK(search_files(sample_project(), "").size() == files_of(sample_project()).size());
}

} // namespace

void test_wrap() {
    std::printf("display: long lines on several rows\n");
    const auto doc = Document::from("    one two three four five six\nshort\n\u65e5\u672c\u8a9e\u65e5\u672c\u8a9e\u65e5\u672c\u8a9e\u65e5\u672c\u8a9e\nabcdefghijklmnopqrstuvwxyz\n", Lang::plain);
    const auto m = DisplayMap::build({}, doc, 4)->with_cells()->with_wrap(16);
    const auto& r = m->rows(0);   // "    one two " / "    three four " / "    five six"
    CHECK(r.indent == 4 && r.next.size() == 2 && r.next[0].col == 12 && r.next[1].col == 23);
    CHECK(m->rows(1).next.empty() && m->extra_rows(0) == 2 && m->extra_in(0, 2) == 2);
    CHECK(m->cell_of(0, 5).row == 0 && m->cell_of(0, 12).row == 1 && m->cell_of(0, 12).x == 4 && m->cell_of(0, 25).row == 2 && m->cell_of(0, 25).x == 6);
    CHECK(m->col_at(0, 1, 4) == 12 && m->col_at(0, 1, 0) == 12 && m->col_at(0, 0, 99) == 11 && m->col_at(0, 2, 6) == 25);
    CHECK(m->rows(2).next.size() == 1 && m->rows(2).next[0].col == 8);   // two cells each
    CHECK(m->rows(3).next.size() == 1 && m->rows(3).next[0].col == 16);  // no space to break at
    bool back = true;   // every column is found again where it is shown
    for (int l = 0; l < 4; ++l)
        for (int c = 0; c < code_points(doc.line(l)); ++c) { const auto at = m->cell_of(l, c); back = back && m->col_at(l, at.row, at.x) == c; }
    CHECK(back);
}

void test_pane_sizes() {
    std::printf("frame plan: a dragged divider's sizes for Lisp\n");
    // side by side, 49 + 49 columns, dragged to 30% / 70%
    CHECK((lisp_pane_cells({49, 49}, {0.3f, 0.7f}, 0) == std::vector<int>{29, 69}));
    CHECK(lisp_pane_cells({49, 49}, {1, 1}, 0).empty());            // as they stand: nothing to say
    CHECK(lisp_pane_cells({49, 49}, {0.001f, 1}, 0).empty());       // no cell left for one
    // stacked, 19 + 19 lines, each with two rows of its own on screen: (21, 21) dragged to 1 : 3
    CHECK((lisp_pane_cells({21, 21}, {1, 3}, 2) == std::vector<int>{9, 29}));
    CHECK((lisp_pane_cells({30, 30, 30}, {1, 2, 3}, 0) == std::vector<int>{15, 30, 45}));
    CHECK(mouse::pane_sizes(true, {3, 5}, {29, 69}) == "(eemacs-pane-sizes t '((3 . 29)(5 . 69)))");
    // Lisp answering with what it was asked for leaves the divider where it was let go
    const std::vector<float> was{49, 49}, mine{0.3f, 0.7f}, asked{29, 69};
    CHECK(choose_split_weights({29, 69}, &was, &mine, &asked) == mine);
    CHECK((choose_split_weights({30, 68}, &was, &mine, &asked) == std::vector<float>{30, 68}));   // its own mind: followed
    CHECK(choose_split_weights({49, 49}, &was, &mine, &asked) == mine);                            // no answer yet
    // the frame got wider (a minimap went): the same shares of more columns move no divider
    CHECK(choose_split_weights({54, 55}, &was, &mine) == mine);
    CHECK(choose_split_weights({32, 77}, &was, &mine, &asked) == mine);                            // the answer, at the new width
    CHECK((choose_split_weights({50, 48}, &was, &mine) == std::vector<float>{50, 48}));            // one column given away: a change
    CHECK(same_split_shares({21, 21}, {26, 25}) && !same_split_shares({21, 21}, {30, 21}) && !same_split_shares({1, 2}, {1, 2, 3}));
}

void test_bidi() {
    std::printf("display: right-to-left text in visual order\n");
    // ab "שלום" cd | אבג 12 דה x | plain | abc אבג
    const auto doc = Document::from("ab \"\u05e9\u05dc\u05d5\u05dd\" cd\n\u05d0\u05d1\u05d2 12 \u05d3\u05d4 x\nplain\nabc \u05d0\u05d1\u05d2\n", Lang::plain);
    const auto m = DisplayMap::build({}, doc, 4)->with_cells();
    CHECK(m->rtl(0) && m->rtl(1) && !m->rtl(2) && m->levels(2).empty());
    // line 0: columns 4..7 are the Hebrew, drawn in cells 7..4
    CHECK(m->span_of(0, 4).x == 7 && m->span_of(0, 7).x == 4 && m->span_of(0, 3).x == 3 && m->span_of(0, 8).x == 8);
    CHECK(m->cell_of(0, 3).x == 3 && m->cell_of(0, 4).x == 4);   // before its first letter: after the quote
    CHECK(m->cell_of(0, 5).x == 7 && m->cell_of(0, 7).x == 5);   // inside: a letter's right edge
    CHECK(m->cell_of(0, 8).x == 8 && m->cell_of(0, 11).x == 11);  // after its last: before the closing quote
    // line 1 begins right to left; the number inside it reads left to right
    const auto lv = m->levels(1);
    CHECK(lv.size() == 11 && lv[0] == 1 && lv[4] == 2 && lv[5] == 2 && lv[7] == 1 && lv[10] == 0);
    CHECK(m->span_of(1, 0).x == 8 && m->span_of(1, 4).x == 3 && m->span_of(1, 5).x == 4 && m->span_of(1, 8).x == 0);
    CHECK(m->cell_of(1, 0).x == 0);                              // the line's start is its left end
    CHECK(m->cell_of(3, 7).x == 7 && m->cell_of(3, 4).x == 4);   // a line that ends right to left: its end is its right end
    bool back = true;   // every position is found again where its caret stands
    for (int l = 0; l < 4; ++l)
        for (int c = 0; c <= code_points(doc.line(l)); ++c) {
            const auto at = m->cell_of(l, c);
            if (m->col_at(l, at.row, at.x) != c) back = false, std::printf("  line %d col %d at %d -> %d\n", l, c, at.x, m->col_at(l, at.row, at.x));
        }
    CHECK(back);
}

void test_markdown() {
    {   // every row of a table, not every other one
        const auto t = eemacs::core::markdown::parse("| a | b |\n|--|--|\n| 1 | 2 |\n| 3 | 4 |\n| 5 | 6 |\n\nafter\n");
        CHECK(t.size() == 2 && t[0].rows.size() == 4);
    }
    std::printf("markdown: blocks and spans\n");
    namespace md = markdown;
    using K = md::Block::Kind;
    const auto d = md::parse("# A *b* title\n\nSome **bold** and `co|de`, a [link](http://x.y \"t\") and snake_case_name\nnext line.\n\n- one\n  - [x] two\n3. three\n\n> quoted\n> more\n\n```cpp\nint x;\n```\n\n| a | b |\n|---|---|\n| 1 | `2\\|3` |\n\n---\n");
    CHECK(d.size() == 9);
    if (d.size() == 9) {
        CHECK(d[0].kind == K::heading && d[0].level == 1 && d[0].spans.size() == 3 && d[0].spans[1].italic);
        CHECK(d[1].kind == K::paragraph && d[1].spans[1].bold && d[1].spans[3].code && d[1].spans[5].link == "http://x.y" &&
              d[1].spans.back().text == " and snake_case_name next line.");
        CHECK(d[2].kind == K::item && d[2].level == 0 && d[3].level == 1 && d[3].marker == "\u2611" && d[4].marker == "3.");
        CHECK(d[5].kind == K::quote && d[5].spans[0].text == "quoted more" && d[6].kind == K::code && d[6].lang == "cpp" && d[6].text == "int x;");
        CHECK(d[7].kind == K::table && d[7].rows.size() == 2 && d[7].rows[1].size() == 2 && d[7].rows[1][1][0].text == "2|3" && d[8].kind == K::rule);
        CHECK(d[0].line == 0 && d[1].line == 2 && d[5].line == 9 && d[5].quote == 1 && d[6].line == 12 && d[0].anchor == "a-b-title");
    }
    // what a README is written with beyond that: names for links, footnotes, pictures, character references, HTML
    {   // a server's escaped <...>: the address ends where the bracket does
        const auto e = md::parse("See &lt;https://json.org&gt; now.");
        CHECK(e.size() == 1 && std::ranges::any_of(e[0].spans, [](const auto& p) { return p.link == "https://json.org" && p.text == p.link; }));
    }
    const auto r = md::parse("---\ntitle: x\n---\nSee [the docs][Docs], [docs] and ![a *logo*](img/l(1).png \"t\")[^n].\n\n[docs]: <https://d.x/y z> \"Docs\"\n[^n]: A *note*.\n\n"
                             "AT&amp;T &copy; &#169; &#x2014; &nope; <kbd>Ctrl</kbd>+<kbd>C</kbd><br>next <b>bold</b> <a href=\"u\">l</a> <me@x.org> <img src=\"p.png\" alt=\"P\">\n");
    CHECK(r.size() == 4);
    if (r.size() == 4) {
        const auto& p = r[0].spans;
        CHECK(r[0].line == 3 && p.size() == 8 && p[1].text == "the docs" && p[1].link == "https://d.x/y z" && p[3].text == "docs" && p[3].link == p[1].link);
        CHECK(p.size() == 8 && p[5].image && p[5].text == "a logo" && p[5].link == "img/l(1).png" && p[6].text == "1" && p[6].link == "#fn-n");
        const auto& q = r[1].spans;
        CHECK(q.size() == 12 && q[0].text == "AT&T \u00a9 \u00a9 \u2014 &nope; " && q[1].code && q[1].text == "Ctrl" && q[3].code && q[4].text == "\nnext ");
        CHECK(q.size() == 12 && q[5].bold && q[7].link == "u" && q[7].text == "l" && q[9].link == "mailto:me@x.org" && q[11].image && q[11].link == "p.png" && q[11].text == "P");
        CHECK(r[2].kind == K::rule && r[3].kind == K::item && r[3].marker == "1." && r[3].anchor == "fn-n" && r[3].spans.size() == 4 && r[3].spans[1].italic);
    }
    // quotes hold blocks, alerts name themselves, what is under an item is the item's, a table's columns have sides
    const auto n = md::parse("> [!WARNING]\n> Mind\n> the gap\n>\n> - one\n> > deeper\n> ```sh\n> ls\n> ```\n\n1. first\n\n   more of it\n\n   ```c\n   int x;\n   ```\n2. second\n\nout\n\n| l | c | r |\n|:--|:-:|--:|\n| 1 | 2 | 3 |\n\n````md\n```\nin\n```\n````\n");
    CHECK(n.size() == 11);
    if (n.size() == 11) {
        CHECK(n[0].kind == K::quote && n[0].quote == 1 && n[0].alert == "warning" && n[0].spans[0].text == "Mind the gap" && n[0].line == 1);
        CHECK(n[1].kind == K::item && n[1].quote == 1 && n[1].alert == "warning" && n[2].kind == K::quote && n[2].quote == 2 && n[2].alert.empty());
        CHECK(n[3].kind == K::code && n[3].quote == 1 && n[3].lang == "sh" && n[3].text == "ls" && n[3].line == 6);
        CHECK(n[4].kind == K::item && n[4].quote == 0 && n[5].kind == K::paragraph && n[5].indent == 1 && n[6].kind == K::code && n[6].indent == 1 && n[6].text == "int x;");
        CHECK(n[7].kind == K::item && n[7].marker == "2." && n[8].kind == K::paragraph && n[8].indent == 0 && n[9].kind == K::table && n[9].align == "lcr");
        CHECK(n[10].kind == K::code && n[10].lang == "md" && n[10].text == "```\nin\n```");
    }
}

void test_colours() {
    using eemacs::core::ColourLiteral;
    using V = std::vector<ColourLiteral>;
    const auto of = [](std::string_view s, bool styles = false) { return eemacs::core::colour_literals(s, styles); };
    CHECK(of("  fill=\"#F0883c\"") == (V{{8, 15, 0xF0, 0x88, 0x3C, 255}}));
    CHECK(of("a: \u00E9 #11223380;") == (V{{5, 14, 0x11, 0x22, 0x33, 0x80}}));   // columns, not bytes
    CHECK(of("fixes #123, #add and &#160; #1234567 x#112233").empty());
    CHECK(of("ink = \"#abc\"") == (V{{7, 11, 0xAA, 0xBB, 0xCC, 255}}));
    CHECK(of("a { color: #abc; }", true) == (V{{11, 15, 0xAA, 0xBB, 0xCC, 255}}));
    CHECK(of("rgb(240, 136, 60) rgba(0 0 0 / 50%)") == (V{{0, 17, 240, 136, 60, 255}, {18, 35, 0, 0, 0, 128}}));
    CHECK(of("hsl(120, 100%, 50%)") == (V{{0, 19, 0, 255, 0, 255}}));
    CHECK(of("rgb(r, g, b) color.rgb(1,2,3) rgb(1, 2").empty());
}

void test_program_titles() {
    std::printf("terminal: a tab named for its program\n");
    CHECK(program_title("\u2733 Fix the parser").text == "Fix the parser" && !program_title("\u2733 Fix the parser").busy);
    CHECK(program_title("\u2802 Fix the parser").text == "Fix the parser" && program_title("\u2802 Fix the parser").busy);   // a spinner: at work
    CHECK(program_title("~/src/eemacs").text == "~/src/eemacs" && program_title("\u00c9tude").text == "\u00c9tude");
    CHECK(program_title(" \u2733 ").text.empty());
    const auto name = [](std::vector<std::string> argv) { return program_name(argv); };
    CHECK(name({"python3", "-c", "import time"}) == "python3");
    CHECK(name({"/usr/bin/top", "-d", "1"}) == "top" && name({"-fish"}) == "fish" && name({}).empty());
    // a script by its own name, not its interpreter's
    CHECK(name({"node", "--no-warnings", "/usr/lib/agent/cli.js", "x"}) == "cli" && name({"python3", "/usr/bin/aider"}) == "aider" && name({"python3"}) == "python3");
}

void test_columns() {
    std::printf("text: columns and bytes agree, however long the line\n");
    std::string line;
    for (int i = 0; i < 3000; ++i) line += i % 7 == 0 ? "\u00e9" : i % 11 == 0 ? "\u65e5" : i % 13 == 0 ? "\U0001F600" : "a";
    CHECK(code_points(line) == 3000);
    bool same = true;
    std::size_t at = 0;
    for (int c = 0; c <= 3001; ++c) {   // against stepping one character at a time
        same = same && col_to_byte(line, c) == at;
        if (at < line.size()) do ++at; while (at < line.size() && (static_cast<unsigned char>(line[at]) & 0xC0) == 0x80);
    }
    CHECK(same);
}

void test_file_index() {
    std::printf("quick open: ranked over the whole project, as fuzzy() scores\n");
    std::string list;
    for (const char* f : {"docs/macro_include.md", "src/main.cpp", "src/util/Matrix.cpp", "tests/main_window_test.cpp", "Makefile", "m/a/i/n.txt"})
        list += std::string(f) + '\0';
    const FileIndex ix(list);
    CHECK(ix.size() == 6);
    const auto top = [&](std::string_view q) { const auto h = ix.rank(q, 10); return h.best.empty() ? std::string() : std::string(h.best[0].path); };
    CHECK(top("main") == "src/main.cpp" && top("matrix") == "src/util/Matrix.cpp" && top("make") == "Makefile");
    CHECK(top("src/ma") == "src/main.cpp" && top("mwt") == "tests/main_window_test.cpp" && top("zzz").empty());
    CHECK(ix.rank("", 3).best.size() == 3 && ix.rank("", 3).total == 6);
    const auto m = ix.rank("main", 1);
    CHECK(m.best[0].matches == (std::vector<int>{4, 5, 6, 7}));   // in the path
    // many files, on several threads: the same answer as one after the other
    std::string many;
    for (int i = 0; i < 20000; ++i) many += "dir" + std::to_string(i % 97) + "/file_" + std::to_string(i) + ".cpp" + '\0';
    many += std::string("src/needle.cpp") + '\0';
    const FileIndex big(std::move(many));
    CHECK(big.rank("needle", 5).total == 1 && big.rank("f199", 5).best.size() == 5 && big.rank("cpp", 5).total == 20001);
}

void test_display_map() {
    std::printf("display: folds, display strings, before/after strings\n");
    const auto doc = Document::from("int f(int x) {\n  a;\n  b;\n}\nend", Lang::plain);
    const std::vector<DisplayEdit> edits{
        {.beg = {0, 13}, .end = {3, 0}, .text = "..."},          // fold the body: line 0 continues with "...}"
        {.beg = {0, 6}, .end = {0, 6}, .text = "x: ", .face = 3}, // an inlay hint before `int x`
        {.beg = {4, 0}, .end = {4, 3}, .text = "END!"},           // a display string
        {.beg = {4, 3}, .end = {4, 3}, .text = " <- ghost"},      // an after-string at eol
    };
    const auto m = DisplayMap::build(edits, doc);
    CHECK(!m->hidden(0) && m->hidden(1) && m->hidden(2) && m->hidden(3) && !m->hidden(4));
    CHECK(m->next_shown(1) == 4 && m->next_shown(4) == 4);
    const auto e0 = m->edits(0);
    CHECK(e0.size() == 2 && e0[0].beg == 6 && e0[0].text == "x: " && e0[0].face == 3 && e0[1].beg == 13 &&
          e0[1].end == 14 && e0[1].text == "...}");
    // columns: before the hint unchanged; after it shifted by 3; inside the fold at its start
    CHECK(m->display_col(0, 4) == 4 && m->display_col(0, 6) == 9 && m->display_col(0, 13) == 16);
    CHECK(m->buffer_col(0, 9) == 6 && m->buffer_col(0, 7) == 6 && m->buffer_col(0, 2) == 2);
    CHECK(m->display_col(4, 3) == 13 && m->display_col(4, 1) == 0);   // "END!" replaces 3 cols, the ghost text after
    CHECK(m->line_hash(4) != 0 && m->line_hash(1) == 0);
    CHECK(DisplayMap::build({}, doc)->empty());
    // in cells: tabs reach their stop, wide characters cover two
    const auto cells = Document::from("\ta\tb\n\u65E5x\nplain\n", Lang::plain);
    const auto c = DisplayMap::build({}, cells, 4)->with_cells();
    CHECK(c->display_col(0, 0) == 0 && c->display_col(0, 1) == 4 && c->display_col(0, 2) == 5 && c->display_col(0, 3) == 8);
    CHECK(c->buffer_col(0, 1) == 0 && c->buffer_col(0, 3) == 1 && c->buffer_col(0, 4) == 1 && c->buffer_col(0, 8) == 3);
    CHECK(c->display_col(1, 1) == 2 && c->buffer_col(1, 2) == 1);
    CHECK(c->edits(2).empty() && c->display_col(2, 3) == 3);
    // a long line is looked through once; two texts grown from the same one are each their own
    const auto lng = Document::from(std::string(9000, 'a') + "\n", Lang::plain);
    const auto flat = lng.apply(replace_range(lng, {0, 3}, {0, 3}, "b")), tabbed = lng.apply(replace_range(lng, {0, 3}, {0, 3}, "\t"));
    const auto lf = DisplayMap::build({}, flat, 4)->with_cells(), lt = DisplayMap::build({}, tabbed, 4)->with_cells();
    for (int i = 0; i < 2; ++i) CHECK(lf->plain(0) && !lt->plain(0) && lf->display_col(0, 8000) == 8000 && lt->display_col(0, 5) == 5 && lt->edits(0).size() == 1);
    // a conjunct is one, with its vowel signs (न्दी: two consonants and a sign, three cells); a consonant and its
    // sign alone are as they were; Tamil's pulli joins nothing
    const auto deva = Document::from("a\u0928\u094D\u0926\u0940b\n\u0939\u093F\n\u0B95\u0BCD\u0B95\n", Lang::plain);
    const auto dv = DisplayMap::build({}, deva, 4)->with_cells();
    const auto de = dv->edits(0);
    CHECK(de.size() == 1 && de[0].own && de[0].beg == 1 && de[0].end == 5 && de[0].width == 3 && dv->display_col(0, 5) == 4);
    CHECK(dv->edits(1).empty());
    const auto te = dv->edits(2);
    CHECK(te.size() == 1 && te[0].beg == 0 && te[0].end == 2 && te[0].width == 1);
    // a key's cap is a picture, two cells; what a code font lacks is put in a cell of its own (half-width kana, Thai)
    const auto cap = DisplayMap::build({}, Document::from("1\uFE0F\u20E3|\n\uFF8A\uFF9D|\n\u0E01\u0E31\u0E1A|\n\u263A|\u26A1|\n", Lang::plain), 4)->with_cells();
    CHECK(cap->display_col(0, 3) == 2 && cap->display_col(1, 2) == 2 && cap->edits(1).size() == 2 && cap->display_col(2, 3) == 2 && cap->edits(2).size() == 2);
    CHECK(cap->edits(3).size() == 2 && cap->display_col(3, 2) == 2 && cap->display_col(3, 3) == 4);
    // क्ष, प्र and र्क are written as one letter: one cell each
    const auto one = Document::from("\u0915\u094D\u0937\u092A\u094D\u0930\u0930\u094D\u0915\n", Lang::plain);
    const auto oe = DisplayMap::build({}, one, 4)->with_cells()->edits(0);
    CHECK(oe.size() == 3 && oe[0].width == 1 && oe[0].end == 3 && oe[1].width == 1 && oe[1].beg == 3 && oe[2].width == 1 && oe[2].end == 9);
}

int main() {
    test_wrap();
    test_bidi();
    test_pane_sizes();
    test_markdown();
    test_colours();
    test_program_titles();
    test_columns();
    test_file_index();
    test_display_map();
    test_table();
    test_keys();
    test_search();
    test_fuzzy();
    {
        std::printf("settings: both names, messages\n");
        for (const auto& s : settings()) CHECK(!s.title.empty() && !s.summary.empty() && !s.group.empty());
        {   // a group's settings are together: a heading is never shown twice on a tab
            std::set<std::pair<std::string_view, std::string_view>> closed;
            const SettingInfo* last = nullptr;
            bool split = false;
            for (const auto& s : settings()) {
                if (last && (last->tab != s.tab || last->group != s.group)) closed.insert({last->tab, last->group});
                split = split || closed.contains({s.tab, s.group});
                last = &s;
            }
            CHECK(!split);
        }
        CHECK(lisp_for(Setting::hl_line, 1) == "(setopt global-hl-line-mode t)");
        CHECK(lisp_for(Setting::line_numbers, 0) == "(setopt display-line-numbers-type 'relative)");
        CHECK(lisp_for(Setting::theme, 0, "nord") == "(load-theme 'nord t)");
        CHECK(setting_message(Setting::line_numbers, 1, true) == "Line numbers: Absolute");
        CHECK(setting_message(Setting::hl_line, 0, false) == "(setopt global-hl-line-mode nil)");
        CHECK(setting_message(Setting::theme, 2, true).empty());
        // every setting has a real variable, and its values read back
        for (const auto& s : settings()) {
            CHECK(!setting_symbol(s.id, Frontend::gui).empty());
            if (s.themes) continue;
            const int n = s.options.empty() ? 2 : static_cast<int>(s.options.size());
            for (int v = 0; v < n; ++v) CHECK(setting_parse(s.id, setting_value(s.id, v)) == v);
        }
        // minor-mode arguments read the way Emacs reads them
        CHECK(setting_parse(Setting::hl_line, "-1") == 0 && setting_parse(Setting::hl_line, "1") == 1);
        CHECK(setting_parse(Setting::hl_line, "'yes") == 1 && lisp_unquote("'nord") == "nord");
    }
    {
        std::printf("custom.el: the Settings page writes what Emacs's Customize writes\n");
        Config c;
        c.set("display-line-numbers-type", "'relative");
        c.set("eemacs-gui-theme", "'nord");
        c.set("global-hl-line-mode", "nil");
        const std::string text = format_custom(c);
        CHECK(text.find("(custom-set-variables") != std::string::npos);
        CHECK(text.find(" '(display-line-numbers-type 'relative)") != std::string::npos);
        CHECK(parse_custom(text) == c);
        // a hand-edited file: comments, two forms, other entries are all kept
        const auto h = parse_custom(";; hi\n(custom-set-variables\n '(a 1)\n ;; note\n '(b \"x y\" t))\n"
                                    "(custom-set-faces '(default ((t (:height 140)))))\n"
                                    "(custom-set-variables '(a 2))");
        CHECK(h.get("a") == "2" && h.get("b") == "\"x y\"" && h.values.size() == 2);

        const auto dir = std::filesystem::temp_directory_path() / "eemacs-core-test";
        std::filesystem::remove_all(dir);
        CHECK(load_custom(dir).values.empty());   // missing → empty
        CHECK(save_custom(dir, c) && load_custom(dir) == c);
        Config over;
        over.set("global-hl-line-mode", "t");
        over.set("eemacs-tui-theme", "'dracula");
        c.merge(over);
        CHECK(c.get("global-hl-line-mode") == "t" && c.get("eemacs-gui-theme") == "'nord" &&
              c.get("eemacs-tui-theme") == "'dracula");
        std::filesystem::remove_all(dir);

        // an older settings.conf is read once, as custom.el variables
        std::filesystem::create_directories(dir);
        { std::ofstream(dir / "settings.conf") << "emacs_mode = 1\nline_numbers = 2\ngui.theme = nord\n"; }
        const auto m = load_custom(dir);
        CHECK(m.get("eemacs-profile") == "'emacs" && m.get("display-line-numbers-type") == "nil" &&
              m.get("eemacs-gui-theme") == "'nord");
        std::filesystem::remove_all(dir);
    }
    {
        std::printf("init.el scan: what the user's Lisp sets, and on which line\n");
        const auto s = scan_init(
            ";;; init.el\n"
            "(setq display-line-numbers-type 'relative\n"
            "      inhibit-startup-screen t)\n"
            "(global-hl-line-mode -1)\n"
            "(use-package emacs\n"
            "  :custom (show-trailing-whitespace nil)\n"
            "  :config (tab-line-mode))\n"
            "(load-theme 'modus-vivendi t)\n"
            ";; (scroll-bar-mode 1)  a comment sets nothing\n");
        auto ov = init_override(s, Setting::line_numbers, Frontend::gui);
        CHECK(ov && ov->lisp == "'relative" && ov->line == 2);
        ov = init_override(s, Setting::hl_line, Frontend::gui);
        CHECK(ov && setting_parse(Setting::hl_line, ov->lisp) == 0 && ov->line == 4);
        ov = init_override(s, Setting::trailing_ws, Frontend::gui);
        CHECK(ov && ov->lisp == "nil" && ov->line == 6);
        ov = init_override(s, Setting::file_tabs, Frontend::tui);   // by its alias, tab-line-mode
        CHECK(ov && setting_parse(Setting::file_tabs, ov->lisp) == 1 && ov->line == 7);
        ov = init_override(s, Setting::theme, Frontend::gui);
        CHECK(ov && lisp_unquote(ov->lisp) == "modus-vivendi" && ov->line == 8);
        CHECK(!init_override(s, Setting::scroll_bar, Frontend::gui));
        CHECK(!init_override(s, Setting::breadcrumbs, Frontend::gui));
    }
    {
        std::printf("init.el: run by an engine when one is set, else scanned; errors say where\n");
        const auto dir = std::filesystem::temp_directory_path() / "eemacs-core-test-init";
        std::filesystem::remove_all(dir);
        CHECK(read_init(dir).sets.empty() && !read_init(dir).error);   // no file: nothing
        std::filesystem::create_directories(dir);
        { std::ofstream(dir / "init.el") << "(setq fill-column 100)\n"; }
        auto r = read_init(dir);
        CHECK(!r.evaluated && r.sets.contains("fill-column"));

        // a runner that "ran" it: its answer is used as is
        set_init_runner(+[](const std::filesystem::path&) -> std::optional<InitResult> {
            return InitResult{.sets = {{"global-hl-line-mode", {"nil", 3}}},
                              .error = InitError{5, "Symbol\u2019s value as variable is void: foo"},
                              .evaluated = true};
        });
        r = read_init(dir);
        CHECK(r.evaluated && !r.sets.contains("fill-column") && r.sets.contains("global-hl-line-mode"));
        CHECK(r.error && r.error->line == 5);
        CHECK(init_error_message(*r.error, false).starts_with("init.el, line 5: Symbol"));
        CHECK(init_error_message(*r.error, true).starts_with("Your init.el stopped at line 5"));

        // a runner that can't (no Emacs Lisp installed): the scan stands in
        set_init_runner(+[](const std::filesystem::path&) -> std::optional<InitResult> { return std::nullopt; });
        r = read_init(dir);
        CHECK(!r.evaluated && r.sets.contains("fill-column"));
        set_init_runner(nullptr);
        std::filesystem::remove_all(dir);

        // what the engine watches: every setting's variable and alias, both themes
        const auto syms = init_symbols();
        const auto has = [&](std::string_view s) { return std::ranges::find(syms, s) != syms.end(); };
        CHECK(has("display-line-numbers-type") && has("eemacs-gui-theme") && has("eemacs-tui-theme") &&
              has("tab-line-mode") && !has("load-theme"));
    }
    {
        std::printf("project: a folder on disk as a tree, dirs first; what .gitignore names is listed, marked; root and find\n");
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() / "eemacs-core-project";
        fs::remove_all(root);
        fs::create_directories(root / ".git");
        fs::create_directories(root / "src" / "deep");
        fs::create_directories(root / "build");
        { std::ofstream(root / ".gitignore") << "build/\n*.o\n"; }
        { std::ofstream(root / "README.md") << "x"; }
        { std::ofstream(root / "b.txt") << "x"; }
        { std::ofstream(root / "src" / "main.cpp") << "x"; }
        { std::ofstream(root / "src" / "main.o") << "x"; }
        { std::ofstream(root / "src" / "deep" / "z.h") << "x"; }
        { std::ofstream(root / "build" / "junk") << "x"; }
        CHECK(Project::root_of(root / "src" / "deep" / "z.h") == fs::weakly_canonical(root));
        const auto p = std::make_shared<Project>(Project::scan(root));
        std::vector<std::string> names;
        for (const auto& n : p->tree()) names.push_back(std::string(n.depth, ' ') + std::string(n.name));
        // everything on disk but .git: the panel shows what a file manager would
        const std::vector<std::string> want = {"build", " junk", "src", " deep", "  z.h", " main.cpp", " main.o",
                                               ".gitignore", "b.txt", "README.md"};
        CHECK(names == want);
        // ... what .gitignore names (and what is under it) marked, to be drawn quieter
        std::vector<std::string> ignored;
        for (const auto& n : p->tree())
            if (n.ignored) ignored.emplace_back(n.name);
        CHECK(ignored == (std::vector<std::string>{"build", "junk", "main.o"}));
        const auto z = p->find(fs::weakly_canonical(root) / "src" / "deep" / "z.h");
        CHECK(z && *z == 4 && p->absolute(*z) == fs::weakly_canonical(root) / "src" / "deep" / "z.h");
        CHECK(p->find(fs::weakly_canonical(root) / "build" / "junk").has_value());
        CHECK(files_of(p->tree()).size() == 5);   // Quick Open leaves the ignored ones out
        const Project moved = std::move(*p);   // views survive a move
        CHECK(moved.tree().size() == 10 && moved.tree()[0].name == "build");
        fs::remove_all(root);
    }
    {
        std::printf("git: diff-hl's marks from a line diff; status and HEAD text from a real repo\n");
        const std::vector<std::string> before = {"a", "b", "c", "d", "e"};
        const auto marks = [&](std::vector<std::string> now) {
            std::string s;
            for (const auto& c : line_changes(before, LineVector{now}))
                s += std::to_string(c.line) + (c.kind == ChangeKind::added ? "+" : c.kind == ChangeKind::modified ? "~" : "-");
            return s;
        };
        CHECK(marks(before).empty());
        CHECK(marks({"a", "b", "X", "d", "e"}) == "2~");
        CHECK(marks({"a", "b", "new", "c", "d", "e"}) == "2+");
        CHECK(marks({"a", "b", "d", "e"}) == "2-");
        CHECK(marks({"a", "X", "Y", "Z", "c", "d", "e"}) == "1~2+3+");
        CHECK(marks({"Q", "a", "b", "c", "d", "e", "R"}) == "0+6+");
        std::vector<std::string> big;
        for (int i = 0; i < 100000; ++i) big.push_back("line " + std::to_string(i));
        auto edited = big;
        edited[50000] = "changed";
        edited.insert(edited.begin() + 70000, "inserted");
        std::string s;
        for (const auto& c : line_changes(big, LineVector{edited})) s += std::to_string(c.line) + ",";
        CHECK(s == "50000,70000,");

        namespace fs = std::filesystem;
        const auto repo = fs::temp_directory_path() / "eemacs-core-git";
        fs::remove_all(repo);
        fs::create_directories(repo / "src");
        { std::ofstream(repo / "src" / "a.c") << "one\ntwo\n"; }
        const auto sh = "cd '" + repo.string() + "' && git init -q && git -c user.email=t@t -c user.name=t add . && "
                        "git -c user.email=t@t -c user.name=t commit -qm init >/dev/null 2>&1";
        if (std::system(sh.c_str()) == 0) {
            { std::ofstream(repo / "src" / "a.c") << "one\nTWO\n"; }
            { std::ofstream(repo / "new.txt") << "n\n"; }
            const auto st = git_status(repo);
            CHECK(st.contains("src/a.c") && st.at("src/a.c") == 'M' && st.contains("src") && st.at("new.txt") == '?');
            const auto head = git_head_lines(repo, "src/a.c");
            CHECK(head && head->size() == 3 && (*head)[1] == "two");
            CHECK(!git_head_lines(repo, "new.txt"));
            {   // a long file, from a UI thread: marks come from a worker, the last ones stay meanwhile
                std::vector<std::string> was(5000, "same");
                std::string now;
                for (int i = 0; i < 5000; ++i) now += i == 4000 ? "changed\n" : "same\n";
                ChangeBars bars("/p", std::make_shared<GitStatus>(GitStatus{{"new.c", '?'}}));
                using H = ChangeBars::Head;
                const auto doc = Document::from(now, Lang::plain);
                CHECK(bars.of("/p/long.c", doc, H::elsewhere).empty() && bars.take_missing().size() == 1 && !bars.take_diff());
                CHECK(bars.adopt_head(bars.generation(), "long.c", was));
                CHECK(bars.of("/p/long.c", doc, H::elsewhere).empty());
                auto d = bars.take_diff();
                CHECK(d.has_value());
                if (d) d->run();
                CHECK(d && bars.adopt_diff(*d));
                CHECK(bars.of("/p/long.c", doc, H::elsewhere).size() >= 1 && bars.of("/p/long.c", doc, H::elsewhere)[0].line == 4000);
                CHECK(!bars.take_diff());   // nothing changed since
                CHECK(bars.all_new("/p/new.c") && !bars.all_new("/p/long.c") && bars.of("/p/new.c", doc, H::elsewhere).empty());
            }
        }
        fs::remove_all(repo);
        CHECK(git_status(fs::temp_directory_path() / "eemacs-no-such-repo").empty());
    }
    {
        std::printf("tree menu: folder vs file, keys only in Emacs Mode\n");
        using K = TreeMenuRow::Kind;
        const auto has = [](const std::vector<TreeMenuRow>& rows, std::string_view label) {
            for (const auto& r : rows) if (r.label == label) return &r;
            return static_cast<const TreeMenuRow*>(nullptr);
        };
        const auto file = tree_menu({.name = "frame.cpp", .emacs = true, .mac = true});
        CHECK(file.front().kind == K::header && file.front().label == "frame.cpp");
        CHECK(has(file, "Open") && has(file, "Open to the Side") && has(file, "Copy Relative Path"));
        CHECK(has(file, "Open to the Side")->keys == "o" && has(file, "Reveal in Finder"));
        CHECK(!has(file, "New File\u2026") && file.back().action == TreeAction::remove);
        const auto dir = tree_menu({.name = "src", .dir = true, .open = true});
        CHECK(has(dir, "New File\u2026") && has(dir, "Collapse") && !has(dir, "Expand") && !has(dir, "Open"));
        CHECK(has(dir, "Show in File Manager"));
        for (const auto& r : dir) CHECK(r.keys.empty());   // the beginner setup hides keys
        CHECK(has(tree_menu({.name = "src", .dir = true}), "Expand"));
        for (const auto& r : dir) CHECK((r.kind == K::item) == r.action.has_value());

        // with a file system behind it: find there, a terminal, cut and paste (Paste once there is something to)
        const auto real = tree_menu({.name = "src", .dir = true, .live = true});
        CHECK(has(real, "Find in Folder\u2026")->action == TreeAction::find_in && has(real, "Open Terminal Here") && has(real, "Duplicate") &&
              has(real, "Cut") && !has(real, "Paste") && !has(dir, "Open Terminal Here"));
        CHECK(has(tree_menu({.name = "a.c", .live = true, .can_paste = true}), "Paste"));
        const auto top = tree_menu({.name = "proj", .dir = true, .live = true, .root = true, .can_paste = true});
        CHECK(has(top, "Find in Project\u2026") && has(top, "Paste") && !has(top, "Delete") && !has(top, "Rename\u2026") && !has(top, "Cut"));
        CHECK(!has(dir, "Download") && !has(real, "Download"));   // a server's folder: files come and go
        const auto away = tree_menu({.name = "src", .dir = true, .live = true, .away = true});
        CHECK(has(away, "Download")->action == TreeAction::download && has(away, "Upload a File Here\u2026") && !has(away, "Show in File Manager"));
        for (const auto& rows : {real, top, away})   // a line only ever between two groups
            for (std::size_t i = 0; i < rows.size(); ++i)
                CHECK(rows[i].kind != K::separator || (i > 0 && i + 1 < rows.size() && rows[i - 1].kind == K::item && rows[i + 1].kind == K::item));

        CHECK(eemacs::core::plain_buffer_name("*Summary nnimap+me@x.org:INBOX*") == "Inbox" && eemacs::core::plain_buffer_name("*Summary comp.lang.c*") == "comp.lang.c" &&
              eemacs::core::plain_buffer_name("*unsent mail to Ann*") == "New mail to Ann" && eemacs::core::plain_buffer_name("*Calculator*") == "Calculator");
        CHECK(!tree_echo(TreeAction::open, "a/b.cpp", true, false));
        const auto cp = tree_echo(TreeAction::copy_relative, "a/b.cpp", true, false);
        CHECK(cp && cp->success && cp->text == "Copied a/b.cpp");
        const auto rn = tree_echo(TreeAction::rename, "a/b.cpp", false, false);
        CHECK(rn && !rn->success && rn->text.starts_with("rename-file: a/b.cpp"));
        CHECK(tree_echo(TreeAction::remove, "x", true, false)->text == "Delete isn't available in this preview yet");
    }
    {
        std::printf("hover: the word under a column, docs per frontend\n");
        const auto w = word_at_col("    lines.push_back(x);", 12);   // inside push_back
        CHECK(w && w->beg == 10 && w->end == 19);
        CHECK(!word_at_col("a + b", 1) && !word_at_col("ab", 2) && !word_at_col("ab", -1));
        const auto u = word_at_col("// \u2014 Gutter", 6);   // after a 3-byte dash: columns, not bytes
        CHECK(u && u->beg == 5 && u->end == 11);
        CHECK(symbol_doc("render", Frontend::tui) && !symbol_doc("render", Frontend::gui));
        CHECK(symbol_doc("Node", Frontend::gui) && !symbol_doc("Node", Frontend::tui));
        const auto g = symbol_doc("TextArea", Frontend::gui), t = symbol_doc("TextArea", Frontend::tui);
        CHECK(g && t && g->signature != t->signature);
        CHECK(symbol_doc("clamp", Frontend::gui) && symbol_doc("clamp", Frontend::tui));   // the standard library
        CHECK(!symbol_doc("nonsense", Frontend::tui));
        CHECK(hover_footer(false, true).empty() && hover_footer(false, false) == "eldoc");
        CHECK(hover_footer(true, false).starts_with("flymake"));
        CHECK(kHoverDelay.count() > 200 && kHoverDelay.count() < 1000);
    }
    {
        std::printf("problems: whole words, counts, labels\n");
        const auto h = find_word("    return h(g, v(x));", "h");   // the whole word, not the h in "return"
        CHECK(h && h->beg == 11 && h->end == 12);
        CHECK(find_word("const Text& t = *vp.text;", "t")->beg == 12);   // skips const, Text, text
        CHECK(!find_word("height", "h") && !find_word("abc", ""));
        CHECK(find_word("// \u2014 x", "x")->beg == 5);   // code-point columns
        for (const Frontend f : {Frontend::gui, Frontend::tui}) {
            const auto ps = sample_problems(f);
            const auto n = count_problems(ps);
            CHECK(!ps.empty() && n.errors == 1 && n.warnings == 2 && n.notes == 0);
        }
        CHECK(problem_label(ProblemSeverity::warning, true) == "Warning");
        CHECK(problem_label(ProblemSeverity::error, false) == "error");
        // the Problems list: errors first, then by line; orderless filtering
        const auto all = search_problems(sample_problems(Frontend::tui), "");
        CHECK(all.size() == 3 && all[0].problem->severity == ProblemSeverity::error);
        CHECK(all[1].problem->line < all[2].problem->line);
        const auto unused = search_problems(sample_problems(Frontend::tui), "unused tab");
        CHECK(unused.size() == 1 && unused[0].problem->word == "kTabWidth" && !unused[0].matches.empty());
        CHECK(search_problems(sample_problems(Frontend::gui), "zzz").empty());
        CHECK(problem_location("a.cpp", 31) == "a.cpp:32" && problem_group(ProblemSeverity::warning) == "WARNINGS");
        CHECK(command_named("flymake-show-buffer-diagnostics") == Command::show_problems);
        // next / previous: buffer order from point, wrapping
        const std::vector<ProblemAt> at = {{31, 11}, {23, 16}, {44, 14}};   // not in buffer order
        auto s = step_problem(at, 0, 0, true);
        CHECK(s && s->index == 1 && !s->wrapped);                          // line 23 first
        s = step_problem(at, 23, 16, true);
        CHECK(s && s->index == 0 && !s->wrapped);                          // on one: the next
        s = step_problem(at, 44, 14, true);
        CHECK(s && s->index == 1 && s->wrapped);                           // past the last: wraps
        s = step_problem(at, 31, 11, false);
        CHECK(s && s->index == 1 && !s->wrapped);
        s = step_problem(at, 10, 0, false);
        CHECK(s && s->index == 2 && s->wrapped);                           // before the first: the last
        CHECK(!step_problem({}, 0, 0, true));
        CHECK(step_problem(at, 31, 5, true)->index == 0);                  // same line, further along
    }
    {
        std::printf("project filter: matching files keep their folders, best match first for Enter\n");
        const auto tree = sample_project();
        const auto f = filter_tree(tree, "tac");
        CHECK(f.files >= 1 && f.best && f.rows.size() == f.matches.size());
        CHECK(tree[static_cast<std::size_t>(f.rows[*f.best])].name == "text_area.cpp");
        // every row is a matching file or a folder above one, in tree order
        for (std::size_t r = 1; r < f.rows.size(); ++r) CHECK(f.rows[r] > f.rows[r - 1]);
        for (std::size_t r = 0; r < f.rows.size(); ++r) {
            const auto& n = tree[static_cast<std::size_t>(f.rows[r])];
            CHECK(n.dir ? f.matches[r].empty() : !f.matches[r].empty());
        }
        CHECK(tree[static_cast<std::size_t>(f.rows[0])].dir);   // its top folder comes first
        CHECK(filter_tree(tree, "").rows.empty() && filter_tree(tree, "zzqq").files == 0);
        CHECK(filter_count(2, true) == "2 files" && filter_count(1, false) == "1 file");
        CHECK(filter_count(0, true) == "No matching files");
        // a '/' adds the folder path: "tui/fr" is tui's frame.cpp, not gui's
        const auto in_tui = filter_tree(tree, "tui/fr");
        CHECK(in_tui.files == 1);
        for (const int r : in_tui.rows) CHECK(path_of(tree, static_cast<std::size_t>(r)).starts_with("tui"));
        const auto under = filter_tree(tree, "tui/");   // everything under tui
        int under_files = 0;
        for (const int r : under.rows) if (!tree[static_cast<std::size_t>(r)].dir) ++under_files;
        CHECK(under.files == under_files && under_files >= 2);
        CHECK(!under.matches.empty() && !under.matches[0].empty());   // the folder's letters are lit
        const auto deep = filter_tree(tree, "g/s/ta/tac");   // fuzzy across the folder path
        CHECK(deep.best && tree[static_cast<std::size_t>(deep.rows[*deep.best])].name == "text_area.cpp");
        CHECK(filter_tree(tree, "zz/tac").files == 0);
    }
    {
        std::printf("palette: wording per reading, counts, key hints\n");
        CHECK(palette_text(PaletteFor::command).placeholder.starts_with("Type a command"));
        CHECK(palette_text(PaletteFor::theme).hint.empty());
        CHECK(result_count(0).empty() && result_count(1) == "1 result" && result_count(12) == "12 results");
        CHECK(palette_keys(PaletteFor::file).find("Enter open") != std::string::npos);
        CHECK(palette_keys(PaletteFor::command).find("Enter run") != std::string::npos);
        CHECK(palette_text_for("project-file").action == "open" && palette_text_for("odd").placeholder.empty());
        CHECK(prompt_placeholder("Find file: ") == "Open file" && prompt_placeholder("Theme: ") == "Theme");
        // the engine's rows as both frontends' palettes list them
        MinibufferView mb;
        mb.category = "command";
        mb.total = 2;
        mb.rows = {{.text = "split-window-right", .annotation = "doc", .keys = "C-x 3", .matches = {}},
                   {.text = "buffer-menu-open", .annotation = "", .keys = "", .matches = {}}};
        auto zed = naming(Profile::beginner, false, false);
        zed.zed_keys = true;
        const auto rows = palette_rows(mb, zed);
        CHECK(rows.size() == 2 && rows[0].text == "Split Right" && rows[0].keys == "Ctrl+X, 3");
        CHECK(rows[1].text == "Buffer menu open");
        CHECK(rows[0].group == "Commands" && rows[1].group == "More commands");   // Emacs's own, after the plain ones, under a heading
        CHECK(rows[0].command == Command::split_right && !rows[1].command);
        mb.rows[0].recent = true;
        CHECK(palette_rows(mb, zed)[0].group == "Recently used");
        // a command of the editor's own that only Lisp has a name for reads by that name, among the editor's
        mb.rows.push_back({.text = "eemacs-markdown-insert-table", .annotation = "Markdown: an empty table", .keys = {}, .matches = {}, .title = "Insert Table"});
        CHECK(palette_rows(mb, zed).back().text == "Insert Table" && palette_rows(mb, zed).back().group == "Commands");
        CHECK(palette_rows(mb, naming(Profile::emacs, false, false)).back().text == "eemacs-markdown-insert-table");
        mb.rows.pop_back();
        mb.rows[0].recent = false;
        mb.input = "u";
        const auto typed = palette_rows(mb, zed);   // typed: the best matches need no heading
        CHECK(!typed[0].group && typed[1].group == "More commands");
        mb.input.clear();
        CHECK(palette_rows(mb, naming(Profile::emacs, false, false))[0].text == "split-window-right");
        mb.category = "search";
        mb.total = 1;
        mb.rows = {{.text = "src/a.cpp:12:4:  int add()", .annotation = "", .keys = "", .matches = {21, 22, 23}}};
        const auto hit = palette_rows(mb, zed);
        CHECK(hit[0].group == "src/a.cpp" && hit[0].text == "int add()" && hit[0].annotation == "line 12");
        CHECK((hit[0].matches == std::vector<int>{4, 5, 6}));
    }
    {
        std::printf("clipboard: region text, paths, messages\n");
        const std::vector<std::string> lines = {"int main() {", "  return 0;", "}", "// \u2014 done"};
        const auto line = [&](int i) { return std::string_view(lines[static_cast<std::size_t>(i)]); };
        CHECK(region_text(line, 0, 4, 0, 8) == "main");
        CHECK(region_text(line, 1, 2, 0, 11) == "{\n  ");   // either order
        CHECK(region_text(line, 0, 0, 2, 1) == "int main() {\n  return 0;\n}");
        CHECK(region_text(line, 3, 3, 3, 4) == "\u2014");   // code points, not bytes
        CHECK(region_text(line, 1, 3, 1, 3).empty());
        CHECK(tree_clipboard(TreeAction::copy_path, "gui/a.cpp") == "~/projects/eemacs/gui/a.cpp");
        CHECK(tree_clipboard(TreeAction::copy_relative, "gui/a.cpp") == "gui/a.cpp");
        CHECK(!tree_clipboard(TreeAction::rename, "gui/a.cpp"));
        CHECK(copy_message("main", true) == "Copied 4 characters" && copy_message("a\nb", true) == "Copied 2 lines");
        CHECK(copy_message("x", false) == "Saved text to the kill ring" && copy_message("", true).empty());
    }
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
