// eemacs::app — commands: what menus, M-x, which-key and keys actually do.

#include "editor/backend.hpp"
#include "editor/reduce.hpp"

#include "editor/web.hpp"

#include <eemacs/core/remote.hpp>
#include <eemacs/core/mouse.hpp>
#include <eemacs/core/clipboard.hpp>
#include <eemacs/core/changes.hpp>
#include <eemacs/core/problems.hpp>
#include <eemacs/core/tabs.hpp>
#include <eemacs/core/quit.hpp>
#include <eemacs/core/undo.hpp>

namespace eemacs::app {

namespace {

/// The window problems are shown in: the selected one if it shows code, else
/// the first that does.
[[nodiscard]] Window* problem_window(Model& m) {
    Window* w = selected_window(m);
    if (!w || is_page(w->buffer.name)) {
        std::optional<WindowId> code;
        for_each_window(m.tree, [&](const Window& x) { if (!code && !is_page(x.buffer.name)) code = x.id; });
        if (code) w = find_window(m.tree, *code);
    }
    return w;
}

/// Show problem `p`: the sample file in a code window, point on its word, the
/// line in the upper third, the message in the echo area (after `note`).
void land_on_problem(Model& m, const eemacs::core::SampleProblem& p, std::string_view note) {
    const Buffer* b = buffer_named(m, "text_area.cpp");
    Window* w = problem_window(m);
    if (!w || !b) return;
    if (w->buffer.name != b->info.name) { show(*w, *b); w->display = Display{}; }
    m.selected = w->id;
    const auto at = eemacs::core::find_word(w->vp.text->line(p.line), p.word);
    w->vp.point = {p.line, at ? at->beg : 0};
    w->vp.mark.reset();
    TextArea::center_on(w->vp, p.line, m.look);   // the line in the upper third, with context above
    message(m, std::string(note) + std::string(eemacs::core::problem_label(p.severity, beginner(m))) + ": " +
                   std::string(p.message),
            p.severity == eemacs::core::ProblemSeverity::error ? echo::Severity::error : echo::Severity::warning);
}

/// The window's version-control hunks, from its gutter marks.
[[nodiscard]] std::vector<eemacs::core::Hunk> hunks_in(const Window& w) {
    std::vector<eemacs::core::ChangedLine> marks;
    for (const auto& f : w.vp.fringe) {
        if (f.mark == FringeMark::added) marks.push_back({f.line, eemacs::core::ChangeKind::added});
        else if (f.mark == FringeMark::modified) marks.push_back({f.line, eemacs::core::ChangeKind::modified});
        else if (f.mark == FringeMark::removed) marks.push_back({f.line, eemacs::core::ChangeKind::removed});
    }
    return eemacs::core::change_hunks(marks);
}

/// C-x v ] / [ (diff-hl): the next / previous changed lines from point, wrapping.
void step_through_changes(Model& m, bool forward) {
    Window* w = problem_window(m);
    if (!w) return;
    const auto hunks = hunks_in(*w);
    std::vector<eemacs::core::ProblemAt> at;
    for (const auto& h : hunks) at.push_back({h.first, 0});
    const auto step = eemacs::core::step_problem(at, w->vp.point.line, w->vp.point.col, forward);
    if (!step) { message(m, eemacs::core::change_summary(hunks, beginner(m)), echo::Severity::hint); return; }
    m.selected = w->id;
    w->vp.point = {hunks[step->index].first, 0};
    w->vp.mark.reset();
    TextArea::center_on(w->vp, w->vp.point.line, m.look);   // the line in the upper third, with context above
    message(m, eemacs::core::hunk_message(hunks, step->index, step->wrapped, beginner(m)));
}

/// M-g n / M-g p (F8 / Shift+F8): the next or previous problem from point, wrapping.
void step_through_problems(Model& m, bool forward) {
    const auto ps = problems_now(m);
    const Buffer* b = buffer_named(m, "text_area.cpp");
    const Window* w = problem_window(m);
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
        message(m, beginner(m) ? "No problems \u2014 nice" : "No more Flymake diagnostics", echo::Severity::success);
        return;
    }
    land_on_problem(m, ps[step->index],
                    step->wrapped && here ? (forward ? "Back to the first \u00B7 " : "Back to the last \u00B7 ") : "");
}

} // namespace

namespace {

[[nodiscard]] Window fresh_from(Model& m, const Window& like) {
    Window w = like;
    w.id = WindowId{m.next_window++};
    w.vp.scroll = std::make_shared<mayag::ScrollState>(*like.vp.scroll);
    return w;
}

} // namespace

void show_edit(Model& m, const Buffer& b) {
    // every window showing it follows, keeping its cursor and view
    std::vector<WindowId> showing;
    for_each_window(std::as_const(m.tree), [&](const Window& x) { if (x.buffer.name == b.info.name) showing.push_back(x.id); });
    for (const WindowId wid : showing)
        if (Window* x = window(m, wid)) {
            x->vp.text = b.text;
            x->vp.fringe = b.fringe;
            x->vp.decorations = b.decorations;
            x->vp.diagnostics = b.diagnostics;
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
    m.edit_run.reset();   // typing after an undo starts a new step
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
    const auto history = eemacs::core::history_of(b->changes);
    const auto plan = eemacs::core::revert_plan(*h, history);
    if (!plan) { message(m, eemacs::core::revert_refusal(h->kind, easy), echo::Severity::hint); return; }
    Buffer before = *b;   // for undo
    // the buffer's text with those lines put back (same line count: nothing else moves)
    auto doc = b->text->doc;
    for (const auto& r : *plan) {   // each line replaced whole, through the document
        const int cols = eemacs::core::code_points(doc.line(r.line));
        doc = doc.apply(eemacs::core::replace_range(doc, {r.line, 0}, {r.line, cols}, r.was));
    }
    b->text = Text::of(std::move(doc));
    const auto on_hunk = [&](int li) { return li >= h->first && li <= h->last; };
    std::erase_if(b->changes, [&](const eemacs::core::LineState& s) { return on_hunk(s.line); });
    for (int li = h->first; li <= h->last; ++li) b->decorations = b->decorations.edited(li, 0, 0);   // rewritten lines lose their matches
    b->info.modified = true;
    refresh_marks(*b);   // a problem on a reverted line is gone, with its counts
    m.edit_run.reset();
    const int n = static_cast<int>(plan->size());
    show_edit(m, *b);
    m.undo.record(std::move(before), *b, eemacs::core::revert_label(n));
    clear_hover(m);
    message(m, eemacs::core::revert_message(n, easy), echo::Severity::success);
}

std::optional<eemacs::core::ChangeKind> change_kind_at(const Model& m, WindowId id, int line) {
    const Window* w = find_window(m.tree, id);
    if (!w) return std::nullopt;
    if (w->vp.all_new) return eemacs::core::ChangeKind::added;
    for (const auto& h : hunks_in(*w))
        if (line >= h.first && line <= h.last) return h.kind;
    return std::nullopt;
}

namespace {

[[nodiscard]] std::vector<eemacs::core::ChangeMenuRow> change_rows(const Model& m, WindowId id, int line) {
    const Window* w = find_window(m.tree, id);
    if (!w) return {};
    for (const auto& h : hunks_in(*w))
        if (line >= h.first && line <= h.last) {
            // the engine: git's own diff does any hunk (Lisp's eemacs-revert-change,
            // eemacs-stage-change); the preview only knows its sample history
            if (on_engine(m)) return eemacs::core::change_menu(h.kind, true, beginner(m), true);
            const Buffer* b = buffer_named(m, w->buffer.name);
            const auto history = b ? eemacs::core::history_of(b->changes) : std::vector<eemacs::core::LineHistory>{};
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
        else out.push_back(menu::Item{std::move(r.label), std::move(r.keys), r.enabled, menu::Check::none, false});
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
    m.selected = at.window;
    if (Window* w = window(m, at.window)) w->vp.point = {at.line, 0};   // the menu was about this line
    const auto action = *rows[static_cast<std::size_t>(item)].action;
    if (on_engine(m) && g_engine &&
        (action == eemacs::core::ChangeAction::revert || action == eemacs::core::ChangeAction::stage)) {
        const std::string id = std::to_string(std::to_underlying(at.window));
        const std::string fn = action == eemacs::core::ChangeAction::revert ? "eemacs-revert-change" : "eemacs-stage-change";
        g_engine->post("(let ((w (eemacs--window-by-id " + id + "))) (when w (with-selected-window w (" + fn + " " +
                       std::to_string(at.line + 1) + "))))");
        return {};
    }
    switch (action) {
    case eemacs::core::ChangeAction::revert: revert_change_at(m, at.window, at.line); break;
    case eemacs::core::ChangeAction::stage: break;   // the preview has no git
    case eemacs::core::ChangeAction::next: step_through_changes(m, true); break;
    case eemacs::core::ChangeAction::previous: step_through_changes(m, false); break;
    case eemacs::core::ChangeAction::summary:
        if (const Window* w = window(m, at.window)) message(m, eemacs::core::change_summary(hunks_in(*w), beginner(m)));
        break;
    }
    return {};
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
            const Window* from = find_window(m.tree, m.selected);
            Window w = from ? fresh_from(m, *from) : Window{};
            w.selected = true;
            w.tabs.reset();
            m.selected = w.id;
            m.tree = WindowNode{std::move(w)};
        }
        m.shown_tab = want;
    }
    std::erase_if(m.tab_layouts, [&](const auto& kv) { return !alive(kv.first); });
}

namespace {

void cycle_numbers(Window& w) {
    w.display.numbers = w.display.numbers == LineNumbers::relative ? LineNumbers::absolute
                      : w.display.numbers == LineNumbers::absolute ? LineNumbers::off
                                                                   : LineNumbers::relative;
}

} // namespace

void show_panel(Model& m, std::string_view which) {
    // its own key or button again: the dock closes
    m.tree_cursor.reset();   // (the keys the project panel had are the file's again)
    if (m.sidebar && m.panel == which) m.sidebar = false;
    else m.sidebar = true, m.panel = which, m.panel_scroll->scroll_to({0, 0});
    if (g_engine) g_engine->post("(eemacs-panel-set '" + std::string(m.sidebar ? m.panel : "files") + ")");
}

Cmd run_asked(Model& m, std::string_view what) {
    if (what == "panel files") { focus_files_panel(m); return {}; }
    if (what.starts_with("web-pictures ")) {   // a preview's menu: as Settings would, and kept
        change_setting(m, eemacs::core::Setting::web_pictures, what.ends_with('1') ? 1 : 0);
        persist_settings(m);
        if (m.snapshot) apply_snapshot(m, m.snapshot);
        return {};
    }
    if (what.starts_with("panel ")) { show_panel(m, what.substr(6)); return {}; }
    if (what.starts_with("keys ")) { eemacs::core::set_own_keys(what.substr(5)); return {}; }
    if (what.starts_with("project ")) {   // Open Folder: its top level now, the rest from a worker
        const std::string dir(what.substr(8));
        // (one on a server: all of it from the worker, nothing here waits for a network)
        g_project = std::make_shared<const eemacs::core::Project>(eemacs::core::remote::place(dir) ? eemacs::core::Project::unread(dir)
                                                                                                   : eemacs::core::Project::scan(dir, 200000, 1));
        m.tree_open.assign(g_project->tree().size(), false);
        m.tree_filter.reset();
        m.sidebar_scroll->scroll_to({0, 0});
        m.git = std::make_shared<const eemacs::core::GitStatus>();
        m.bars.reset(g_project->root(), m.git);
        m.branch = g_project->branch();
        m.shown_file.clear();
        m.reveal.clear();
        m.whole_tree = false;
        m.sidebar = true;
        if (m.panel != "files") show_panel(m, "files");
        m.rescan_wanted = true;
        return read_wanted(m);
    }
    if (what.starts_with("zoom ")) {
        const int by = what == "zoom 1" ? 1 : what == "zoom -1" ? -1 : 0;
        if (web_zoom(m, by)) return {};   // a web page (or a picture) is what is looked at: it is what grows
        if (zoom_picture(m, {}, by > 0 ? PictureZoom::in : by < 0 ? PictureZoom::out : PictureZoom::whole)) return {};
        using eemacs::core::Setting;
        change_setting(m, Setting::code_font_size, by == 0 ? 2 : std::clamp(m.prefs.code_font_size + by, 0, 4));
        return {};
    }
    if (what.starts_with("theme ")) {
        what.remove_prefix(6);
        if (const auto i = theme_pick(what)) change_setting(m, eemacs::core::Setting::theme, static_cast<int>(*i));
        return {};
    }
    const auto c = eemacs::core::command_named(what);
    return c ? run(m, *c) : Cmd{};
}

Cmd run(Model& m, Command c) {
    if (engine_command(m, c)) return {};   // an editing command: Lisp runs it
    Window* w = selected_window(m);
    const auto say = [&](std::string s, echo::Severity sev = echo::Severity::info) { message(m, std::move(s), sev); };
    switch (c) {
    case Command::quit:
        // edits not saved: ask first (Enter / Esc keep editing; the dialog's second card really quits)
        if (m.undo.unsaved() && !std::holds_alternative<overlay::QuitPrompt>(m.overlay)) {
            dismiss(m);
            m.overlay = overlay::QuitPrompt{};
            return {};
        }
        return Cmd::quit();
    case Command::save_buffer:
        if (w) {
            Buffer* b = nullptr;
            for (auto& x : m.buffers)
                if (x.info.name == w->buffer.name) b = &x;
            if (!b || (!b->info.modified && !m.undo.unsaved())) { say(eemacs::core::nothing_to_save(beginner(m)), echo::Severity::hint); break; }
            b->info.modified = false;   // in memory: the preview never writes the file
            m.undo.mark_saved();
            show_edit(m, *b);
            say(eemacs::core::save_message(b->info.name, beginner(m)), echo::Severity::success);
        }
        break;
    case Command::execute_command: open_minibuffer(m, Reading::command); break;
    case Command::quick_open:      open_minibuffer(m, Reading::file); break;
    case Command::show_problems:   open_minibuffer(m, Reading::problem); break;
    case Command::next_problem:    step_through_problems(m, true); break;
    case Command::prev_problem:    step_through_problems(m, false); break;
    case Command::filter_tree:     start_tree_filter(m); break;
    case Command::vc_next_action:  m.overlay = overlay::Magit{}; break;   // commit: magit's transient
    case Command::vc_diff:
        if (const Window* pw = problem_window(m)) say(eemacs::core::change_summary(hunks_in(*pw), beginner(m)));
        break;
    case Command::next_change:     step_through_changes(m, true); break;
    case Command::prev_change:     step_through_changes(m, false); break;
    case Command::revert_change:   if (w) revert_change_at(m, w->id, w->vp.point.line); break;
    case Command::undo:            return undo_or_redo(m, false);
    case Command::redo:            return undo_or_redo(m, true);
    case Command::switch_buffer:
    case Command::find_file:       open_minibuffer(m, Reading::buffer); break;
    case Command::load_theme:
        if (on_engine(m) && g_engine) {   // Lisp asks, as for everything; the pick comes back as "theme NAME"
            std::string names;
            std::string raw;
            for (std::size_t i = 0; i < themes::count(); ++i) {
                const auto name = themes::name(i);
                names += eemacs::core::mouse::lisp_str(beginner(m) ? eemacs::core::friendly_theme(name) : std::string(name)) + " ";
                raw += eemacs::core::mouse::lisp_str(std::string(name)) + " ";
            }
            const std::string now(themes::name(m.theme % themes::count()));
            g_engine->post("(eemacs--choose-theme '(" + names + ") '(" + raw + ") " +
                           eemacs::core::mouse::lisp_str(beginner(m) ? eemacs::core::friendly_theme(now) : now) + ")");
        } else open_minibuffer(m, Reading::theme);
        break;
    case Command::next_theme:      apply_theme(m, m.theme + 1); break;
    case Command::split_below:
    case Command::split_right:
        if (w) {
            const Window fresh = fresh_from(m, *w);
            const WindowId id = fresh.id;
            split_window(m.tree, w->id, c == Command::split_below ? Axis::column : Axis::row, fresh,
                         SplitId{m.next_split++});
            m.selected = id;
        }
        break;
    case Command::delete_window:
        if (w && std::holds_alternative<Split>(m.tree.node)) {
            delete_window(m.tree, w->id);
            std::optional<WindowId> first;
            for_each_window(m.tree, [&](const Window& x) { if (!first) first = x.id; });
            if (first) m.selected = *first;
        } else {
            say(beginner(m) ? "This is the only pane \u2014 there's nothing to close"
                            : "Attempt to delete the sole ordinary window",
                beginner(m) ? echo::Severity::hint : echo::Severity::error);
        }
        break;
    case Command::delete_other_windows:
        if (w) { Window keep = *w; m.tree = WindowNode{std::move(keep)}; }
        break;
    case Command::other_window: {
        std::vector<WindowId> ids;
        for_each_window(m.tree, [&](const Window& x) { ids.push_back(x.id); });
        const auto it = std::ranges::find(ids, m.selected);
        if (!ids.empty()) m.selected = (it == ids.end() || it + 1 == ids.end()) ? ids.front() : *(it + 1);
        break;
    }
    case Command::balance_windows: {
        std::function<void(WindowNode&)> all = [&](WindowNode& n) {
            if (auto* s = std::get_if<Split>(&n.node)) {
                balance(*s);
                for (auto& ch : s->children) all(ch);
            }
        };
        all(m.tree);
        break;
    }
    case Command::toggle_line_numbers:
    case Command::toggle_hl_line:
    case Command::toggle_scroll_bar:
    case Command::toggle_indent_guides:
    case Command::toggle_sideline: {
        using S = eemacs::core::Setting;
        if (m.snapshot) {   // one answer for every file, the one the Settings page shows
            if (c == Command::toggle_line_numbers) {
                const int now = current_setting(m, S::line_numbers);   // relative, absolute, off
                change_setting(m, S::line_numbers, beginner(m) ? (now == 2 ? 1 : 2) : (now + 1) % 3);
                break;
            }
            const S s = c == Command::toggle_hl_line ? S::hl_line : c == Command::toggle_scroll_bar ? S::scroll_bar
                      : c == Command::toggle_indent_guides ? S::indent_guides : S::sideline;
            change_setting(m, s, current_setting(m, s) ? 0 : 1);
            break;
        }
        if (!w) break;
        if (c == Command::toggle_line_numbers) cycle_numbers(*w);
        else if (c == Command::toggle_hl_line) w->display.hl_line = !w->display.hl_line;
        else if (c == Command::toggle_scroll_bar) w->display.scroll_bar = !w->display.scroll_bar;
        else if (c == Command::toggle_indent_guides) w->display.indent_guides = !w->display.indent_guides;
        else w->display.sideline = !w->display.sideline;
        break;
    }
    case Command::toggle_header_line:   if (w) w->header_line = !w->header_line; break;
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
            say(eemacs::core::copy_message(text, beginner(m)), echo::Severity::success);
            return mayag::WriteClipboard{std::move(text)};
        }
        break;
    case Command::cut:   return cut_region(m);
    case Command::paste:   // the window answers at once with a Pasted
        if (w && !is_page(w->buffer.name)) return mayag::ReadClipboard<Msg>{[](std::string s) -> Msg { return Pasted{std::move(s)}; }};
        break;
    case Command::magit_status:      m.overlay = overlay::Magit{}; break;
    case Command::complete_at_point: if (w) m.overlay = overlay::Corfu{w->id}; break;
    case Command::eldoc:             if (w) m.overlay = overlay::Eldoc{w->id}; break;
    case Command::record_macro:
        m.macro = !m.macro;
        if (beginner(m)) say(m.macro ? "Recording keystrokes\u2026 run Record Keystrokes again to stop"
                                     : "Recorded. Replay it from the command palette");
        else say(m.macro ? "Defining kbd macro\u2026" : "Keyboard macro defined");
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
        say(beginner(m) ? "Click: place cursor \u00B7 double/triple-click: word/line \u00B7 drag: select, resize panes \u00B7 "
                          "right-click: actions \u00B7 scroll: scroll"
                        : "mouse-1 point \u00B7 double/triple: word/line \u00B7 drag: region, dividers, mode lines \u00B7 "
                          "mouse-3: menu \u00B7 wheel: scroll",
            echo::Severity::hint);
        break;
    case Command::toggle_profile:
        set_profile(m, beginner(m) ? Profile::emacs : Profile::beginner);
        say(beginner(m) ? "Emacs Mode off \u2014 plain names and " + std::string(m.keymap == mayag::Keymap::mac ? "\u2318" : "platform") +
                              " shortcuts"
                        : "Emacs Mode on \u2014 Lisp names, C-x notation, *scratch* and init.el are back",
            echo::Severity::success);
        break;
    case Command::welcome:
        if (w) { set_profile(m, m.profile); if (const Buffer* b = buffer_named(m, "Welcome")) show(*w, *b); }
        break;
    case Command::settings:
        if (w) {
            if (const Buffer* b = buffer_named(m, "Settings")) show(*w, *b);
            w->display.numbers = LineNumbers::off;
            w->display.fill_column.reset();
            w->display.indent_guides = false;
        }
        break;
    case Command::open_config:
        if (w) if (const Buffer* b = buffer_named(m, "init.el")) { show(*w, *b); w->display = Display{}; }
        break;
    case Command::toggle_sidebar:
        m.sidebar = !m.sidebar;
        break;
    case Command::choose_setup:
        dismiss(m);
        m.overlay = overlay::Onboarding{beginner(m) ? 0 : 1};
        break;
    case Command::about: say("eemacs 0.1 \u2014 a type-driven Emacs UI on mayag (C++26, GPU)"); break;
    default:
        say(std::string(label_for(m, c)) + (beginner(m) ? " isn't available in this preview yet"
                                                        : " (not on the widget bench)"),
            echo::Severity::hint);
        break;
    }
    return {};
}

Cmd accept(Model& m) {
    if (!m.minibuffer) return {};
    const auto cands = candidates(m);
    const int sel = m.minibuffer->selected;
    const Reading r = m.minibuffer->reading;
    const std::string input = m.minibuffer->input;
    m.minibuffer.reset();
    if (sel < 0 || sel >= static_cast<int>(cands.size())) {
        message(m, beginner(m) ? "Nothing matches that" : "[No match]", echo::Severity::warning);
        return {};
    }
    const std::string& pick = cands[static_cast<std::size_t>(sel)].text;
    switch (r) {
    case Reading::command:
        for (const auto& c : commands())
            if (c.name == pick || c.title == pick) return run(m, c.id);
        break;
    case Reading::buffer:
    case Reading::file:
        if (const Buffer* b = buffer_named(m, pick); b && selected_window(m)) {
            Window& w = *selected_window(m);
            const bool was_page = is_page(w.buffer.name);
            show(w, *b);
            if (was_page && !is_page(pick)) w.display = Display{};
        } else {
            message(m, beginner(m) ? pick + " isn't loaded in this preview \u2014 try text_area.cpp or README.md"
                                   : "find-file: " + pick + " (widget bench: sample files only)",
                    echo::Severity::hint);
        }
        break;
    case Reading::theme:
        if (const auto i = theme_pick(pick)) apply_theme(m, *i);
        break;
    case Reading::problem: {
        const auto live = problems_now(m);
    const auto hits = eemacs::core::search_problems(live, input);
        land_on_problem(m, *hits[static_cast<std::size_t>(sel)].problem, "");
        break;
    }
    }
    return {};
}

Cmd activate_menu(Model& m, MenuId id, int i) {
    const MenuSpec spec = id == kContextMenu ? context_spec(m) : menu_spec(m, id);
    if (i < 0 || i >= static_cast<int>(spec.entries.size())) return {};
    const auto* it = std::get_if<menu::Item>(&spec.entries[static_cast<std::size_t>(i)]);
    if (!it || !it->enabled) return {};
    const auto action = spec.actions[static_cast<std::size_t>(i)];
    m.open_menu.reset();
    m.menu_sel.reset();
    m.overlay = overlay::None{};
    if (!action) return {};
    if (*action == Command::switch_buffer && id == MenuId{3} && m.snapshot && g_engine) {   // a buffer: Lisp switches
        std::string name;
        for (const char ch : it->label) {
            if (ch == '"' || ch == '\\') name += '\\';
            name += ch;
        }
        g_engine->post("(when (get-buffer \"" + name + "\") (switch-to-buffer \"" + name + "\"))");
        return {};
    }
    if (*action == Command::switch_buffer && id == MenuId{3} && buffer_named(m, it->label)) {
        if (const Buffer* b = buffer_named(m, it->label); b && selected_window(m)) show(*selected_window(m), *b);
        return {};
    }
    // a switch whose effect may be out of sight (indent guides in a file without indentation) says what it now is
    if (it->check == menu::Check::on || it->check == menu::Check::off) {
        const std::string label = it->label;
        const bool was_on = it->check == menu::Check::on;
        Cmd c = run(m, *action);
        if (*action != Command::toggle_profile && *action != Command::record_macro)
            message(m, label + (was_on ? ": off" : ": on"), echo::Severity::hint);
        return c;
    }
    return run(m, *action);
}

} // namespace eemacs::app
