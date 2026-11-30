// demo — commands: what menus, M-x, which-key and keys actually do.

#include "demo/reduce.hpp"

#include <maya/core/hit.hpp>

#include <eemacs/core/clipboard.hpp>
#include <eemacs/core/changes.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/core/quit.hpp>
#include <eemacs/core/undo.hpp>

namespace demo {

void dismiss(Model& m) {
    m.open_menu.reset();
    m.menu_sel.reset();
    m.overlay = overlay::None{};
    m.minibuffer.reset();
    m.keys.clear();
}

Window* window(Model& m, WindowId id) { return find_window(m.tree.root, id); }

void select_window(Model& m, WindowId id) {
    if (window(m, id)) m.selected = id;
}

void sync_tab_layout(Model& m) {
    const int want = m.tabs.current_id();
    const auto alive = [&](int id) { return std::ranges::find(m.tabs.ids, id) != m.tabs.ids.end(); };
    if (want != m.shown_tab) {
        // the layout on screen belongs to the tab we're leaving (unless it was just closed)
        if (alive(m.shown_tab)) m.tab_layouts[m.shown_tab] = {m.tree, m.selected};
        if (auto it = m.tab_layouts.find(want); it != m.tab_layouts.end()) {
            m.tree = it->second.tree;
            m.selected = it->second.selected;
            m.tab_layouts.erase(it);
        } else {
            // a new tab: one window, showing what the selected window showed
            const Window* from = find_window(m.tree.root, m.selected);
            Window w = from ? *from : Window{};
            w.id = WindowId{m.next_window++};
            w.selected = true;
            w.tabs.reset();
            m.tree.root = WindowNode{std::move(w)};
            m.selected = std::get<Window>(m.tree.root.node).id;
        }
        m.shown_tab = want;
    }
    std::erase_if(m.tab_layouts, [&](const auto& kv) { return !alive(kv.first); });
}

int rows_of(WindowId id) {
    if (const auto r = maya::hit_rect(encode(target::TextArea{id}))) return r->h;
    return 20;
}

namespace {

/// The window problems are shown in: the selected one if it shows code, else
/// the first that does.
[[nodiscard]] Window* problem_window(Model& m) {
    Window* w = selected_window(m);
    if (!w || is_page(w->buffer.name)) {
        std::optional<WindowId> code;
        for_each_window(m.tree.root, [&](const Window& x) { if (!code && !is_page(x.buffer.name)) code = x.id; });
        w = code ? window(m, *code) : w;
    }
    return w;
}

/// Show problem `p` in `w`: the sample file, point on its word, the line in
/// the upper third, the message in the echo area (after `note`, if any).
void land_on(Model& m, Window& w, const eemacs::core::SampleProblem& p, std::string_view note) {
    if (const Buffer* b = buffer_named(m, "text_area.cpp"); b && w.buffer.name != b->info.name) show(m, w, *b);
    m.selected = w.id;
    const auto at = eemacs::core::find_word(w.vp.text->line(p.line), p.word);
    w.vp.point = {p.line, at ? at->beg : 0};
    w.vp.mark.reset();
    const int rows = rows_of(w.id);
    w.vp.top = std::max(0, p.line - rows / 3);   // the line in the upper third, with context above
    clamp_view(w, rows);
    message(m, std::string(note) + std::string(eemacs::core::problem_label(p.severity, beginner(m))) + ": " +
                   std::string(p.message),
            p.severity == eemacs::core::ProblemSeverity::error ? echo::Severity::error : echo::Severity::warning);
}

} // namespace

namespace {

/// The selected code window's version-control hunks, from its gutter marks.
[[nodiscard]] std::vector<eemacs::core::Hunk> hunks_in(const Window& w) {
    std::vector<eemacs::core::ChangedLine> marks;
    for (const auto& f : w.vp.fringe) {
        if (f.mark == FringeMark::added) marks.push_back({f.line, eemacs::core::ChangeKind::added});
        else if (f.mark == FringeMark::modified) marks.push_back({f.line, eemacs::core::ChangeKind::modified});
        else if (f.mark == FringeMark::removed) marks.push_back({f.line, eemacs::core::ChangeKind::removed});
    }
    return eemacs::core::change_hunks(marks);
}

} // namespace

void step_through_changes(Model& m, bool forward) {
    Window* w = problem_window(m);
    if (!w) return;
    const auto hunks = hunks_in(*w);
    std::vector<eemacs::core::ProblemAt> at;
    for (const auto& h : hunks) at.push_back({h.first, 0});
    const auto step = eemacs::core::step_problem(at, w->vp.point.line, w->vp.point.col, forward);
    if (!step) { message(m, eemacs::core::change_summary(hunks, beginner(m))); return; }
    m.selected = w->id;
    w->vp.point = {hunks[step->index].first, 0};
    w->vp.mark.reset();
    const int rows = rows_of(w->id);
    w->vp.top = std::max(0, w->vp.point.line - rows / 3);
    clamp_view(*w, rows);
    message(m, eemacs::core::hunk_message(hunks, step->index, step->wrapped, beginner(m)));
}

void summarise_changes(Model& m) {
    if (const Window* w = problem_window(m)) message(m, eemacs::core::change_summary(hunks_in(*w), beginner(m)));
}

void show_edit(Model& m, const Buffer& b) {
    // every window showing it follows, keeping its cursor and view
    std::vector<WindowId> showing;
    for_each_window(std::as_const(m.tree.root), [&](const Window& x) { if (x.buffer.name == b.info.name) showing.push_back(x.id); });
    for (const WindowId wid : showing)
        if (Window* x = window(m, wid)) {
            x->vp.text = b.text;
            x->vp.fringe = b.fringe;
            x->vp.decorations = b.decorations;
            x->vp.diagnostics = b.diagnostics;
            x->vp.scroll_marks = b.scroll_marks;
            x->vp.point.line = std::clamp(x->vp.point.line, 0, std::max(0, b.text->line_count() - 1));
            x->vp.point.col = std::min(x->vp.point.col, col_count(b.text->line(x->vp.point.line)));
            x->buffer.modified = b.info.modified;
            x->buffer.diagnostics = b.info.diagnostics;
        }
}

Cmd undo_or_redo(Model& m, bool redo) {
    const bool easy = beginner(m);
    auto step = redo ? m.undo.redo() : m.undo.undo();
    if (!step) { message(m, eemacs::core::nothing_to_undo(redo, easy), echo::Severity::hint); return {}; }
    const Buffer& state = redo ? step->after : step->before;
    for (auto& b : m.buffers)
        if (b.info.name == state.info.name) {
            b = state;
            show_edit(m, b);
        }
    clear_hover(m);
    message(m, eemacs::core::undo_message(step->label, redo, easy));
    return {};
}

void revert_change_at(Model& m, WindowId id, int line) {
    Window* w = window(m, id);
    if (!w) return;
    const bool easy = beginner(m);
    const auto hunks = hunks_in(*w);
    const eemacs::core::Hunk* h = nullptr;
    for (const auto& x : hunks)
        if (line >= x.first && line <= x.last) h = &x;
    Buffer* b = nullptr;
    for (auto& x : m.buffers)
        if (x.info.name == w->buffer.name) b = &x;
    if (!h || !b) { message(m, eemacs::core::revert_refusal(std::nullopt, easy), echo::Severity::hint); return; }
    const auto history = b->info.name == "text_area.cpp" ? eemacs::core::sample_history(false)
                                                         : std::span<const eemacs::core::LineHistory>{};
    const auto plan = eemacs::core::revert_plan(*h, history);
    if (!plan) { message(m, eemacs::core::revert_refusal(h->kind, easy), echo::Severity::hint); return; }
    Buffer before = *b;   // for undo
    // the buffer's text with those lines put back (same line count: nothing else moves)
    std::vector<std::string> lines = b->text->lines;
    for (const auto& r : *plan) lines[static_cast<std::size_t>(r.line)] = std::string(r.was);
    std::string src;
    for (std::size_t i = 0; i < lines.size(); ++i) src += lines[i] + (i + 1 < lines.size() ? "\n" : "");
    b->text = Text::make(src, b->text->lang);
    const auto on_hunk = [&](int li) { return li >= h->first && li <= h->last; };
    std::erase_if(b->fringe, [&](const FringeAt& f) { return on_hunk(f.line); });
    std::erase_if(b->decorations, [&](const Decoration& d) { return on_hunk(d.range.beg.line) || on_hunk(d.range.end.line); });
    std::erase_if(b->diagnostics, [&](const Diagnostic& d) { return on_hunk(d.range.beg.line); });
    std::erase_if(b->scroll_marks, [&](const ScrollMark& s) { return on_hunk(s.line); });
    b->info.modified = true;
    {   // the status bar's counts: a problem on a reverted line is gone
        const auto live = problems_now(m);
        const auto c = eemacs::core::count_problems(live);
        b->info.diagnostics = {.errors = c.errors, .warnings = c.warnings, .notes = c.notes};
    }
    const int n = static_cast<int>(plan->size());
    show_edit(m, *b);
    m.undo.record(std::move(before), *b, eemacs::core::revert_label(n));
    clear_hover(m);
    message(m, eemacs::core::revert_message(n, easy));
}

std::optional<eemacs::core::ChangeKind> change_kind_at(const Model& m, WindowId id, int line) {
    const Window* w = find_window(m.tree.root, id);
    if (!w) return std::nullopt;
    for (const auto& h : hunks_in(*w))
        if (line >= h.first && line <= h.last) return h.kind;
    return std::nullopt;
}

namespace {

[[nodiscard]] std::vector<eemacs::core::ChangeMenuRow> change_rows(const Model& m, WindowId id, int line) {
    const Window* w = find_window(m.tree.root, id);
    if (!w) return {};
    for (const auto& h : hunks_in(*w))
        if (line >= h.first && line <= h.last) {
            const auto history = w->buffer.name == "text_area.cpp" ? eemacs::core::sample_history(false)
                                                                  : std::span<const eemacs::core::LineHistory>{};
            return eemacs::core::change_menu(h.kind, eemacs::core::revert_plan(h, history).has_value(), beginner(m));
        }
    return {};
}

} // namespace

std::vector<menu::Entry> change_menu_entries(const Model& m, WindowId id, int line) {
    std::vector<menu::Entry> out;
    for (auto& r : change_rows(m, id, line)) {
        using K = eemacs::core::ChangeMenuRow::Kind;
        if (r.kind == K::header) out.push_back(menu::Header{std::move(r.label)});
        else if (r.kind == K::separator) out.push_back(menu::Separator{});
        else out.push_back(menu::Item{.label = std::move(r.label), .keys = std::move(r.keys), .enabled = r.enabled});
    }
    return out;
}

Cmd activate_change_menu(Model& m, int item) {
    const auto* cm = std::get_if<overlay::ChangeMenu>(&m.overlay);
    if (!cm) return {};
    const auto at = *cm;
    m.overlay = overlay::None{};
    const auto rows = change_rows(m, at.window, at.line);
    if (item < 0 || item >= static_cast<int>(rows.size()) || !rows[static_cast<std::size_t>(item)].action ||
        !rows[static_cast<std::size_t>(item)].enabled)
        return {};
    select_window(m, at.window);
    if (Window* w = window(m, at.window)) w->vp.point = {at.line, 0};   // the menu was about this line
    switch (*rows[static_cast<std::size_t>(item)].action) {
    case eemacs::core::ChangeAction::revert: revert_change_at(m, at.window, at.line); break;
    case eemacs::core::ChangeAction::next: step_through_changes(m, true); break;
    case eemacs::core::ChangeAction::previous: step_through_changes(m, false); break;
    case eemacs::core::ChangeAction::summary: summarise_changes(m); break;
    }
    return {};
}

void go_to_problem(Model& m, std::string_view input, int index) {
    const auto live = problems_now(m);
    const auto hits = eemacs::core::search_problems(live, input);
    if (index < 0 || index >= static_cast<int>(hits.size())) return;
    if (Window* w = problem_window(m); w && buffer_named(m, "text_area.cpp"))
        land_on(m, *w, *hits[static_cast<std::size_t>(index)].problem, "");
}

void step_through_problems(Model& m, bool forward) {
    const auto ps = problems_now(m);
    const Buffer* b = buffer_named(m, "text_area.cpp");
    Window* w = problem_window(m);
    if (!w || !b) return;
    std::vector<eemacs::core::ProblemAt> at;
    for (const auto& p : ps) {
        const auto span = eemacs::core::find_word(b->text->line(p.line), p.word);
        at.push_back({p.line, span ? span->beg : 0});
    }
    // from point in the sample file; from another file, start at the first (or last) one
    const bool here = w->buffer.name == b->info.name;
    const Pos from = here ? w->vp.point : forward ? Pos{-1, 0} : Pos{b->text->line_count(), 0};
    const auto step = eemacs::core::step_problem(at, from.line, from.col, forward);
    if (!step) {
        message(m, beginner(m) ? "No problems \u2014 nice" : "No more Flymake diagnostics");
        return;
    }
    const std::string_view note = step->wrapped && here ? (forward ? "Back to the first \u00B7 " : "Back to the last \u00B7 ") : "";
    land_on(m, *w, ps[step->index], note);
}

void clamp_view(Window& w, int rows) {
    const int n = w.vp.text->line_count();
    w.vp.point.line = std::clamp(w.vp.point.line, 0, std::max(0, n - 1));
    w.vp.point.col = std::clamp(w.vp.point.col, 0, col_count(w.vp.text->line(w.vp.point.line)));
    w.vp.top = std::clamp(w.vp.top, 0, std::max(0, n - 1));
    if (w.vp.point.line < w.vp.top) w.vp.top = w.vp.point.line;
    if (w.vp.point.line >= w.vp.top + rows) w.vp.top = w.vp.point.line - rows + 1;
}

namespace {

[[nodiscard]] Window fresh_from(Model& m, const Window& like) {
    Window w = like;
    w.id = WindowId{m.next_window++};
    return w;
}

void cycle_numbers(Window& w) {
    w.display.numbers = w.display.numbers == LineNumbers::relative ? LineNumbers::absolute
                      : w.display.numbers == LineNumbers::absolute ? LineNumbers::off
                                                                   : LineNumbers::relative;
}

} // namespace

Cmd run(Model& m, Command c) {
    Window* w = selected_window(m);
    const auto say = [&](std::string s) { message(m, std::move(s)); };
    switch (c) {
    case Command::quit:
        // edits not saved: ask first (Enter / Esc keep editing; the dialog's second card really quits)
        if (m.undo.unsaved() && !std::holds_alternative<overlay::QuitPrompt>(m.overlay)) {
            dismiss(m);
            m.overlay = overlay::QuitPrompt{};
            return {};
        }
        return Cmd::batch(Cmd(maya::osc(22, "default")), Cmd::quit(0));
    case Command::save_buffer:
        if (w) {
            Buffer* b = nullptr;
            for (auto& x : m.buffers)
                if (x.info.name == w->buffer.name) b = &x;
            if (!b || (!b->info.modified && !m.undo.unsaved())) { say(eemacs::core::nothing_to_save(beginner(m))); break; }
            b->info.modified = false;   // in memory: the preview never writes the file
            m.undo.mark_saved();
            show_edit(m, *b);
            say(eemacs::core::save_message(b->info.name, beginner(m)));
        }
        break;
    case Command::execute_command: open_minibuffer(m, Reading::command); break;
    case Command::switch_buffer:   open_minibuffer(m, Reading::buffer); break;
    case Command::quick_open:      open_minibuffer(m, Reading::file); break;
    case Command::show_problems:   open_minibuffer(m, Reading::problem); break;
    case Command::next_problem:    step_through_problems(m, true); break;
    case Command::filter_tree:     start_tree_filter(m); break;
    case Command::vc_next_action:  m.overlay = overlay::Magit{}; break;   // commit: magit's transient
    case Command::vc_diff:         summarise_changes(m); break;
    case Command::next_change:     step_through_changes(m, true); break;
    case Command::prev_change:     step_through_changes(m, false); break;
    case Command::revert_change:   if (w) revert_change_at(m, w->id, w->vp.point.line); break;
    case Command::undo:            return undo_or_redo(m, false);
    case Command::redo:            return undo_or_redo(m, true);
    case Command::prev_problem:    step_through_problems(m, false); break;
    case Command::load_theme:      open_minibuffer(m, Reading::theme); break;
    case Command::next_theme:      apply_theme(m, m.theme + 1); break;
    case Command::find_file:       open_minibuffer(m, Reading::buffer); break;
    case Command::split_below:
    case Command::split_right:
        if (w) {
            const Window fresh = fresh_from(m, *w);
            const WindowId id = fresh.id;
            split_window(m.tree.root, w->id, c == Command::split_below ? Axis::column : Axis::row,
                         fresh, SplitId{m.next_split++});
            m.selected = id;
            say(std::string(label_for(m, c)));
        }
        break;
    case Command::delete_window:
        if (w && std::holds_alternative<Split>(m.tree.root.node)) {
            delete_window(m.tree.root, w->id);
            std::optional<WindowId> first;
            for_each_window(m.tree.root, [&](const Window& x) { if (!first) first = x.id; });
            if (first) m.selected = *first;
        } else {
            if (beginner(m)) message(m, "This is the only pane \u2014 there's nothing to close", echo::Severity::hint);
            else message(m, "Attempt to delete minibuffer or sole ordinary window", echo::Severity::error);
        }
        break;
    case Command::delete_other_windows:
        if (w) { Window keep = *w; m.tree.root = WindowNode{std::move(keep)}; }
        break;
    case Command::other_window: {
        std::vector<WindowId> ids;
        for_each_window(m.tree.root, [&](const Window& x) { ids.push_back(x.id); });
        const auto it = std::ranges::find(ids, m.selected);
        if (!ids.empty())
            m.selected = (it == ids.end() || it + 1 == ids.end()) ? ids.front() : *(it + 1);
        break;
    }
    case Command::toggle_line_numbers: if (w) cycle_numbers(*w); break;
    case Command::toggle_hl_line:      if (w) w->display.hl_line = !w->display.hl_line; break;
    case Command::toggle_scroll_bar:   if (w) w->display.scroll_bar = !w->display.scroll_bar; break;
    case Command::toggle_header_line:  if (w) w->header_line = !w->header_line; break;
    case Command::toggle_tab_line:
        if (w) {
            if (w->tabs) w->tabs.reset();
            else {
                w->tabs.emplace();
                for (const auto& b : m.buffers) w->tabs->push_back({b.info.name, b.info.modified});
            }
        }
        break;
    case Command::mark_whole_buffer:
        if (w) {
            const int last = w->vp.text->line_count() - 1;
            w->vp.mark = Pos{0, 0};
            w->vp.point = {last, col_count(w->vp.text->line(last))};
            say("Mark set");
        }
        break;
    case Command::copy:
        if (w && w->vp.mark) {
            const Text& t = *w->vp.text;
            std::string text = eemacs::core::region_text([&](int i) { return t.line(i); }, w->vp.mark->line,
                                                         w->vp.mark->col, w->vp.point.line, w->vp.point.col);
            w->vp.mark.reset();
            if (text.empty()) break;
            say(eemacs::core::copy_message(text, beginner(m)));
            return maya::WriteClipboard{std::move(text)};   // OSC 52: the system clipboard, even over ssh
        }
        break;
    case Command::cut:
        say(beginner(m) ? "This preview can't change files yet" : "Buffer is read-only in the UI demo"); break;
    case Command::magit_status:   m.overlay = overlay::Magit{}; break;
    case Command::complete_at_point:
        if (w) m.overlay = overlay::Corfu{w->id};
        break;
    case Command::record_macro:
        m.macro = !m.macro;
        if (beginner(m)) say(m.macro ? "Recording keystrokes... run Record Keystrokes again to stop"
                                     : "Recorded. Replay it from the command palette");
        else say(m.macro ? "Defining kbd macro..." : "Keyboard macro defined");
        break;
    // workspace tabs: core's tab-bar-mode model; the echo area says where you are
    case Command::new_tab:  m.tabs.add(); sync_tab_layout(m); say(eemacs::core::tab_message(m.tabs, beginner(m))); break;
    case Command::next_tab: m.tabs.next(); sync_tab_layout(m); say(eemacs::core::tab_message(m.tabs, beginner(m))); break;
    case Command::prev_tab: m.tabs.previous(); sync_tab_layout(m); say(eemacs::core::tab_message(m.tabs, beginner(m))); break;
    case Command::close_tab:
        if (m.tabs.close()) { sync_tab_layout(m); say(eemacs::core::tab_message(m.tabs, beginner(m))); }
        else say(beginner(m) ? "This is the only tab" : "Attempt to delete the sole tab");
        break;
    case Command::close_other_tabs: {
        const int n = m.tabs.close_others();
        sync_tab_layout(m);
        say(n == 0 ? std::string(beginner(m) ? "This is the only tab" : "No other tabs")
                   : "Closed " + std::to_string(n) + (n == 1 ? " other tab" : " other tabs"));
        break;
    }
    case Command::describe_mouse:
        say(beginner(m) ? "Click: place cursor \u00b7 double/triple-click: word/line \u00b7 drag: select, resize panes "
                          "\u00b7 right-click: actions \u00b7 wheel: scroll"
                        : "mouse-1 point/select \u00b7 double/triple: word/line \u00b7 drag: region/dividers/mode lines "
                          "\u00b7 mouse-3: menu \u00b7 wheel: scroll (S-wheel: hscroll)");
        break;
    case Command::toggle_profile:
        set_profile(m, beginner(m) ? Profile::emacs : Profile::beginner);
        message(m, beginner(m) ? "Emacs Mode off \u2014 plain names, Ctrl+X style keys"
                               : "Emacs Mode on \u2014 Lisp names, C-x notation, *scratch* and init.el are back",
                echo::Severity::info);
        break;
    case Command::toggle_sidebar:
        m.sidebar = !m.sidebar;
        break;
    case Command::choose_setup:
        dismiss(m);
        m.overlay = overlay::Onboarding{beginner(m) ? 0 : 1};
        break;
    case Command::settings:
        if (w) if (const Buffer* b = buffer_named(m, "Settings")) {
            show(m, *w, *b);
            m.page_top = 0;
        }
        break;
    case Command::open_config:
        if (w) if (const Buffer* b = buffer_named(m, "init.el")) show(m, *w, *b);
        break;
    case Command::about:
        say("eemacs 0.1 \u2014 a type-driven Emacs UI on maya (C++26)"); break;
    default:
        say(std::string(label_for(m, c)) + (beginner(m) ? " isn't available in this preview yet"
                                                        : " (UI demo: no editing core yet)"));
        break;
    }
    return {};
}

void open_minibuffer(Model& m, Reading r) {
    m.open_menu.reset();
    m.overlay = overlay::None{};
    m.minibuffer = MinibufferState{.reading = r};
}

Cmd accept(Model& m) {
    if (!m.minibuffer) return {};
    const auto cands = candidates(m);
    const int sel = m.minibuffer->selected;
    const Reading r = m.minibuffer->reading;
    const std::string input = m.minibuffer->input;
    m.minibuffer.reset();
    if (sel < 0 || sel >= static_cast<int>(cands.size())) {
        message(m, "[No match]", echo::Severity::warning);
        return {};
    }
    const std::string& pick = cands[static_cast<std::size_t>(sel)].text;
    switch (r) {
    case Reading::command:
        if (const auto c = eemacs::core::command_named(pick)) return run(m, *c);
        break;
    case Reading::buffer:
    case Reading::file:
        if (const Buffer* b = buffer_named(m, pick); b && selected_window(m))
            show(m, *selected_window(m), *b);
        else
            message(m, beginner(m) ? pick + " isn't loaded in this preview \u2014 try text_area.cpp or README.md"
                                   : "find-file: " + pick + " (UI demo: not loaded)",
                    echo::Severity::hint);
        break;
    case Reading::theme:
        for (std::size_t i = 0; i < themes::all().size(); ++i)
            if (themes::all()[i].name == pick) apply_theme(m, i);
        break;
    case Reading::problem:
        go_to_problem(m, input, sel);
        break;
    }
    return {};
}

Cmd activate_menu(Model& m, MenuId id, int i) {
    if (id == kTreeMenu) {
        const auto* t = std::get_if<overlay::TreeMenu>(&m.overlay);
        return t ? activate_tree_menu(m, t->row, i) : Cmd{};
    }
    if (id == kChangeMenu) return activate_change_menu(m, i);
    const MenuSpec spec = id == kContextMenu ? context_spec(m) : menu_spec(m, id);
    if (i < 0 || i >= static_cast<int>(spec.entries.size())) return {};
    const auto* it = std::get_if<menu::Item>(&spec.entries[static_cast<std::size_t>(i)]);
    if (!it || !it->enabled) return {};
    const auto action = spec.actions[static_cast<std::size_t>(i)];
    m.open_menu.reset();
    m.menu_sel.reset();
    m.overlay = overlay::None{};
    if (!action) return {};
    // Buffers menu: the item label names the buffer.
    if (*action == Command::switch_buffer && id == MenuId{3} && buffer_named(m, it->label)) {
        if (const Buffer* b = buffer_named(m, it->label); b && selected_window(m))
            show(m, *selected_window(m), *b);
        return {};
    }
    return run(m, *action);
}

} // namespace demo
