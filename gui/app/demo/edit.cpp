// demo — typing in a buffer: text, Enter, Tab, Backspace, Delete and cutting
// a selection edit the selected pane's buffer. Whatever is pinned to a line
// follows the edit: change marks (with what each line was, for the hover
// card and revert), problems, breakpoints and search highlights. Each run of
// keystrokes is one undo step.

#include "demo/reduce.hpp"

#include <eemacs/core/clipboard.hpp>

namespace demo {

namespace {

constexpr std::string_view kSample = "text_area.cpp";   // the buffer with sample problems and history

[[nodiscard]] FringeMark mark_of(eemacs::core::ChangeKind k) noexcept {
    using K = eemacs::core::ChangeKind;
    return k == K::added ? FringeMark::added : k == K::removed ? FringeMark::removed : FringeMark::modified;
}

[[nodiscard]] Buffer* buffer_of(Model& m, std::string_view name) {
    for (auto& b : m.buffers)
        if (b.info.name == name) return &b;
    return nullptr;
}

[[nodiscard]] eemacs::core::TextPos tp(Pos p) noexcept { return {p.line, p.col}; }
[[nodiscard]] Pos pos(eemacs::core::TextPos p) noexcept { return {p.line, p.col}; }

[[nodiscard]] bool editable(Model& m, const Window& w) {
    if (is_page(w.buffer.name)) return false;
    const Buffer* b = buffer_of(m, w.buffer.name);
    if (!b || b->info.readonly) {
        message(m, eemacs::core::read_only_message(w.buffer.name, beginner(m)), echo::Severity::warning);
        return false;
    }
    return true;
}

/// Ranges pinned to lines (a buffer's own diagnostics): those on
/// the edited line go, the rest move with their lines.
template <class T> void follow(std::vector<T>& xs, const eemacs::core::TextEdit& e) {
    std::erase_if(xs, [&](const T& x) { return !eemacs::core::moved_line(e, x.range.beg.line) || x.range.beg.line == e.first ||
                                               !eemacs::core::moved_line(e, x.range.end.line); });
    for (auto& x : xs) {
        x.range.beg.line = *eemacs::core::moved_line(e, x.range.beg.line);
        x.range.end.line = *eemacs::core::moved_line(e, x.range.end.line);
    }
}

/// Apply `e` to the selected window's buffer, record it for undo (joining
/// the run it continues), and show it everywhere.
void apply(Model& m, Window& w, const eemacs::core::TextEdit& e, eemacs::core::EditKind kind, Pos start) {
    Buffer* b = buffer_of(m, w.buffer.name);
    if (!b) return;
    if (!e.changed) { w.vp.mark.reset(); return; }
    Buffer before = *b;
    eemacs::core::track_edit(b->changes, e, b->text->line(e.first));
    for (int& li : b->problem_lines) li = eemacs::core::follow_line(e, li);
    for (auto& f : b->fringe)
        if (f.mark == FringeMark::breakpoint) f.line = eemacs::core::follow_line(e, f.line);
    b->decorations = b->decorations.edited(e.first, e.removed, e.shift());   // recorded, not rewritten
    if (b->info.name != kSample) follow(b->diagnostics, e);   // the sample's are rebuilt from its problems
    // the document takes the edit: the touched lines relexed, through the
    // bottom of the pane (what's below catches up when idle)
    const auto& sc = *w.vp.scroll;
    const int screen_end = static_cast<int>((sc.offset.y + std::max(sc.viewport.y, 600.0f)) / std::max(1.0f, m.look.line_h)) + 1;
    b->text = Text::of(b->text->doc.apply(e, nullptr, std::max(screen_end, e.first + e.added + 1)));
    b->info.modified = true;
    refresh_marks(*b);

    // other windows on this buffer keep their place in the text
    std::vector<WindowId> others;
    for_each_window(std::as_const(m.tree), [&](const Window& x) {
        if (x.id != w.id && x.buffer.name == b->info.name) others.push_back(x.id);
    });
    for (const WindowId id : others)
        if (Window* x = window(m, id)) {
            x->vp.point.line = eemacs::core::follow_line(e, x->vp.point.line);
            if (x->vp.mark) x->vp.mark->line = eemacs::core::follow_line(e, x->vp.mark->line);
        }
    w.vp.point = pos(e.point);
    w.vp.mark.reset();
    b->point = w.vp.point;
    show_edit(m, *b);
    reveal(w, m.look);

    const bool joins = eemacs::core::continues(m.edit_run, b->info.name, kind, tp(start), m.undo.depth());
    if (!joins || !m.undo.merge_last(*b)) {
        m.undo.record(std::move(before), *b, std::string(eemacs::core::edit_label(kind)));
        m.edit_run = eemacs::core::EditRun{b->info.name, kind, {}, 0, 0};
    }
    m.edit_run->end = e.point;
    m.edit_run->depth = m.undo.depth();
    ++m.edit_run->count;
    clear_hover(m);
    if (std::holds_alternative<overlay::Corfu>(m.overlay) || std::holds_alternative<overlay::Eldoc>(m.overlay))
        m.overlay = overlay::None{};
}

/// The selection, if there is one (mark set and not at point).
[[nodiscard]] std::optional<std::pair<Pos, Pos>> selection(const Window& w) {
    if (!w.vp.mark || *w.vp.mark == w.vp.point) return std::nullopt;
    return std::minmax(*w.vp.mark, w.vp.point);
}

} // namespace

std::vector<eemacs::core::SampleProblem> live_problems_of(const Buffer& b) {
    if (b.info.name != kSample) return {};
    const auto all = eemacs::core::sample_problems(eemacs::core::Frontend::gui);
    std::vector<eemacs::core::SampleProblem> at;
    for (std::size_t i = 0; i < all.size(); ++i) {
        auto p = all[i];
        if (i < b.problem_lines.size()) p.line = b.problem_lines[i];
        if (p.line >= 0) at.push_back(p);
    }
    return eemacs::core::live_problems(at, [&](int i) { return b.text->line(i); });
}

void start_tracking(Buffer& b) {
    std::vector<eemacs::core::ChangedLine> marks;
    for (const auto& f : b.fringe) {
        if (f.mark == FringeMark::added) marks.push_back({f.line, eemacs::core::ChangeKind::added});
        else if (f.mark == FringeMark::modified) marks.push_back({f.line, eemacs::core::ChangeKind::modified});
        else if (f.mark == FringeMark::removed) marks.push_back({f.line, eemacs::core::ChangeKind::removed});
    }
    const bool sample = b.info.name == kSample;
    b.changes = eemacs::core::line_states(marks, sample ? eemacs::core::sample_history(true)
                                                        : std::span<const eemacs::core::LineHistory>{});
    b.problem_lines.clear();
    if (sample)
        for (const auto& p : eemacs::core::sample_problems(eemacs::core::Frontend::gui)) b.problem_lines.push_back(p.line);
    refresh_marks(b);
}

void refresh_marks(Buffer& b) {
    std::erase_if(b.fringe, [](const FringeAt& f) { return f.mark != FringeMark::breakpoint; });
    for (const auto& c : b.changes) b.fringe.push_back({c.line, mark_of(c.kind)});
    if (b.info.name != kSample) return;
    // the gutter dot and scroll-bar tick come from the diagnostics themselves
    b.diagnostics.clear();
    const auto live = live_problems_of(b);
    for (const auto& p : live) {
        const auto at = eemacs::core::find_word(b.text->line(p.line), p.word);
        const Range r = at ? Range{{p.line, at->beg}, {p.line, at->end}} : Range{{p.line, 0}, {p.line, 0}};
        b.diagnostics.push_back({r,
                                 p.severity == eemacs::core::ProblemSeverity::error     ? Severity::error
                                 : p.severity == eemacs::core::ProblemSeverity::warning ? Severity::warning
                                                                                        : Severity::note,
                                 std::string(p.message)});
    }
    const auto n = eemacs::core::count_problems(live);
    b.info.diagnostics = {.errors = n.errors, .warnings = n.warnings, .notes = n.notes};
}

Cmd type_text(Model& m, std::string_view text) {
    Window* w = selected_window(m);
    if (!w || !editable(m, *w)) return {};
    const Text& lines = *w->vp.text;
    if (const auto sel = selection(*w))   // typing over a selection replaces it
        { apply(m, *w, eemacs::core::replace_range(lines, tp(sel->first), tp(sel->second), text), eemacs::core::EditKind::typing, sel->first); return {}; }
    const Pos p = w->vp.point;
    apply(m, *w, eemacs::core::replace_range(lines, tp(p), tp(p), text), eemacs::core::EditKind::typing, p);
    return {};
}

Cmd newline(Model& m) {
    const Window* w = selected_window(m);
    if (!w) return {};
    // keep the line's indentation, as electric-indent does
    const auto line = w->vp.text->line(w->vp.point.line);
    const auto indent = line.substr(0, std::min(line.find_first_not_of(" \t"), byte_of_col(line, w->vp.point.col)));
    return type_text(m, "\n" + std::string(indent == line ? std::string_view{} : indent));
}

Cmd indent(Model& m) {
    const Window* w = selected_window(m);
    if (!w) return {};
    const int col = w->vp.point.col;
    return type_text(m, std::string(static_cast<std::size_t>(4 - col % 4), ' '));
}

Cmd delete_char(Model& m, bool forward) {
    Window* w = selected_window(m);
    if (!w || !editable(m, *w)) return {};
    const Text& lines = *w->vp.text;
    if (const auto sel = selection(*w))
        { apply(m, *w, eemacs::core::replace_range(lines, tp(sel->first), tp(sel->second), ""), eemacs::core::EditKind::deleting, sel->first); return {}; }
    const Pos p = w->vp.point;
    const auto e = forward ? eemacs::core::delete_forward(lines, tp(p)) : eemacs::core::delete_backward(lines, tp(p));
    apply(m, *w, e, eemacs::core::EditKind::deleting, p);
    return {};
}

Cmd cut_region(Model& m) {
    Window* w = selected_window(m);
    if (!w) return {};
    const auto sel = selection(*w);
    if (!sel) { message(m, beginner(m) ? "Select some text to cut first" : "The mark is not set now, so there is no region", echo::Severity::hint); return {}; }
    if (!editable(m, *w)) return {};
    const Text& t = *w->vp.text;
    std::string text = eemacs::core::region_text([&](int i) { return t.line(i); }, sel->first.line, sel->first.col,
                                                 sel->second.line, sel->second.col);
    apply(m, *w, eemacs::core::replace_range(t, tp(sel->first), tp(sel->second), ""), eemacs::core::EditKind::deleting, sel->first);
    m.edit_run.reset();   // a cut is its own undo step
    std::string said = eemacs::core::copy_message(text, beginner(m));
    if (said.starts_with("Copied")) said.replace(0, 6, "Cut");
    message(m, std::move(said), echo::Severity::success);
    return mayag::WriteClipboard{std::move(text)};
}

Cmd update(Model& m, const Pasted& p) {
    clear_hover(m);
    std::string text = p.text;
    std::erase(text, '\r');
    if (text.empty()) return {};
    if (m.minibuffer) {   // one line, at the cursor
        auto& mb = *m.minibuffer;
        std::ranges::replace(text, '\n', ' ');
        mb.input.insert(byte_of_col(mb.input, mb.cursor), text);
        mb.cursor += col_count(text);
        mb.selected = 0;
        mb.offset = 0;
        return {};
    }
    m.edit_run.reset();   // a paste is its own undo step
    Cmd c = type_text(m, text);
    m.edit_run.reset();
    return c;
}

} // namespace demo
