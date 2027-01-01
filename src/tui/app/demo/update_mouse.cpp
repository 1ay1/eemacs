// demo — mouse. Raw reports go through Pointer; this file only ever sees
// typed gestures addressed to typed targets.

#include "demo/reduce.hpp"

#include <maya/core/hit.hpp>

namespace demo {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

using Cmds = std::vector<Cmd>;

[[nodiscard]] Range line_range(const Text& t, int a, int b) {
    if (a > b) std::swap(a, b);
    const int last = t.line_count() - 1;
    const Pos end = b < last ? Pos{b + 1, 0} : Pos{last, col_count(t.line(last))};
    return {{a, 0}, end};
}

/// Keep point inside the window after the view scrolled under it.
void follow_view(Window& w, int rows) {
    auto& p = w.vp.point;
    if (p.line < w.vp.top) p.line = w.vp.top;
    if (p.line >= w.vp.top + rows) p.line = w.vp.top + rows - 1;
    p.col = std::min(p.col, col_count(w.vp.text->line(p.line)));
}

void scroll(Window& w, int lines, int cols) {
    const int n = w.vp.text->line_count();
    const int rows = rows_of(w.id);
    w.vp.top = std::clamp(w.vp.top + lines, 0, std::max(0, n - std::max(1, rows / 2)));
    w.vp.hscroll = std::max(0, w.vp.hscroll + cols);
    follow_view(w, rows);
}

[[nodiscard]] std::optional<WindowId> window_of(const Target& t) {
    return std::visit(overloaded{
        [](const target::TextArea& x) -> std::optional<WindowId> { return x.window; },
        [](const target::Gutter& x) -> std::optional<WindowId> { return x.window; },
        [](const target::ScrollBar& x) -> std::optional<WindowId> { return x.window; },
        [](const target::ModeLine& x) -> std::optional<WindowId> { return x.window; },
        [](const target::ModeLineSeg& x) -> std::optional<WindowId> { return x.window; },
        [](const target::HeaderCrumb& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageAction& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageRecent& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageSetting& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageTab& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PreviewButton& x) -> std::optional<WindowId> { return x.window; },
        [](const auto&) -> std::optional<WindowId> { return std::nullopt; },
    }, t);
}

void begin_seam(Model& m, SplitId split, int index, Axis axis) {
    const Cell p = m.pointer.position();
    m.grab = grab::Seam{split, index, axis, axis == Axis::row ? p.x : p.y};
}

// ── press ────────────────────────────────────────────────────────────────

void on_press(Model& m, const gesture::Press& p, Cmds&) {
    const Target& t = p.at.target;
    const bool on_menu = std::holds_alternative<target::MenuTitle>(t) || std::holds_alternative<target::MenuItem>(t);
    if (!on_menu) { m.open_menu.reset(); m.menu_sel.reset(); }
    if ((std::holds_alternative<overlay::Context>(m.overlay) || std::holds_alternative<overlay::TreeMenu>(m.overlay) ||
         std::holds_alternative<overlay::ChangeMenu>(m.overlay)) &&
        !std::holds_alternative<target::MenuItem>(t))
        m.overlay = overlay::None{};
    if (std::holds_alternative<overlay::Help>(m.overlay)) m.overlay = overlay::None{};
    // the floating palette closes on a press outside it (the minibuffer of Emacs Mode stays)
    if (m.minibuffer && beginner(m) && !std::holds_alternative<target::Palette>(t) &&
        !std::holds_alternative<target::Minibuffer>(t) && !std::holds_alternative<target::Candidate>(t)) {
        m.minibuffer.reset();
        m.grab = grab::None{};
        return;
    }
    if (std::holds_alternative<overlay::Corfu>(m.overlay) && !std::holds_alternative<target::PopupItem>(t))
        m.overlay = overlay::None{};
    m.grab = grab::None{};
    // a press outside the panel hands the keys back to the file (the filter stays shown)
    if (m.tree_filter && !std::holds_alternative<target::SidebarRow>(t) && !std::holds_alternative<target::SidebarFilter>(t))
        m.tree_filter->typing = false;

    std::visit(overloaded{
        [&](const target::TextArea& x) {
            select_window(m, x.window);
            Window* w = window(m, x.window);
            if (!w) return;
            const Text& txt = *w->vp.text;
            const Pos pos = TextArea::pos_at(txt, w->vp.top, w->vp.hscroll, p.at.local);
            if (p.button == Button::right) {
                m.overlay = overlay::Context{m.pointer.position()};
                return;
            }
            if (p.button == Button::middle) {
                w->vp.point = pos;
                message(m, "mouse-2: yank at click (UI demo)", echo::Severity::hint);
                return;
            }
            if (p.mods.shift) {                       // extend the region
                if (!w->vp.mark) w->vp.mark = w->vp.point;
                w->vp.point = pos;
                m.grab = grab::Select{x.window, *w->vp.mark, {*w->vp.mark, *w->vp.mark}, 1};
                return;
            }
            switch (p.count) {
            case 1:
                w->vp.point = pos;
                w->vp.mark.reset();
                m.grab = grab::Select{x.window, pos, {pos, pos}, 1};
                break;
            case 2: {
                const Range r = word_at(txt, pos);
                w->vp.mark = r.beg;
                w->vp.point = r.end;
                m.grab = grab::Select{x.window, r.beg, r, 2};
                break;
            }
            default: {
                const Range r = line_range(txt, pos.line, pos.line);
                w->vp.mark = r.beg;
                w->vp.point = r.end;
                m.grab = grab::Select{x.window, r.beg, r, 3};
                break;
            }
            }
        },
        [&](const target::Gutter& x) {
            select_window(m, x.window);
            Window* w = window(m, x.window);
            if (!w) return;
            const int line = std::clamp(w->vp.top + p.at.local.y, 0, w->vp.text->line_count() - 1);
            if (p.button == Button::right && change_kind_at(m, x.window, line)) {   // a change mark: its menu
                clear_hover(m);
                m.overlay = overlay::ChangeMenu{m.pointer.position(), x.window, line};
                return;
            }
            const Range r = line_range(*w->vp.text, line, line);
            w->vp.mark = r.beg;
            w->vp.point = r.end;
            m.grab = grab::Select{x.window, r.beg, r, 3};
        },
        [&](const target::ScrollBar& x) {
            Window* w = window(m, x.window);
            if (!w) return;
            w->vp.top = ScrollBar::top_for(p.at.local.y, w->vp.text->line_count(), p.at.size.h);
            follow_view(*w, p.at.size.h);
            m.grab = grab::Thumb{x.window};
        },
        [&](const target::Divider& x) { begin_seam(m, x.split, x.index, Axis::row); },
        [&](const target::ModeLine& x) {
            select_window(m, x.window);
            if (const auto s = seam_below(m.tree.root, x.window)) begin_seam(m, s->split, s->index, Axis::column);
        },
        [&](const target::ModeLineSeg& x) {
            select_window(m, x.window);
            if (const auto s = seam_below(m.tree.root, x.window)) begin_seam(m, s->split, s->index, Axis::column);
        },
        [&](const target::MenuTitle& x) {
            m.open_menu = m.open_menu == x.menu ? std::nullopt : std::optional<MenuId>(x.menu);
            m.menu_sel.reset();
        },
        [&](const target::Candidate& x) {
            if (!m.minibuffer) return;
            m.minibuffer->selected = x.index;
        },
        [&](const target::Minibuffer&) {
            if (!m.minibuffer) return;
            m.minibuffer->cursor = std::clamp(p.at.local.x - minibuffer_input_offset(m), 0,
                                              col_count(m.minibuffer->input));
        },
        [](const auto&) {},
    }, t);
}

// ── click (press + release on the same target, no drag) ──────────────────

[[nodiscard]] std::string seg_help(const Window& w, ModeSeg s, std::string& title) {
    switch (s) {
        case ModeSeg::badge:       title = "Window " + std::to_string(w.number); return "mouse-1: select window";
        case ModeSeg::modified:    title = w.buffer.modified ? "Buffer modified" : "Buffer saved";
                                   return w.buffer.readonly ? "read-only" : "mouse-1: save-buffer";
        case ModeSeg::buffer:      title = w.buffer.name; return "mouse-1: switch-to-buffer";
        case ModeSeg::position:    title = "Line, column, percent"; return "mouse-1: cycle line numbers";
        case ModeSeg::vc:          title = "Git: " + w.buffer.vc_branch.value_or("-"); return "mouse-1: magit-dispatch";
        case ModeSeg::major_mode:  title = "Major mode: " + w.buffer.major_mode; return "mouse-1: describe-mode";
        case ModeSeg::minor_modes: {
            title = "Diagnostics & minor modes";
            std::string s2;
            for (const auto& mm : w.buffer.minor_modes) s2 += mm + " ";
            return s2;
        }
        case ModeSeg::encoding:    title = "Coding system " + w.buffer.encoding; return "mouse-1: set-buffer-file-coding-system";
        case ModeSeg::eol:         title = "End of line"; return "mouse-1: cycle LF / CRLF / CR";
        case ModeSeg::diagnostics: title = "Problems"; return "mouse-1: flymake-show-buffer-diagnostics";
    }
    return {};
}

void on_click(Model& m, const gesture::Click& c, Cmds& cmds) {
    std::visit(overloaded{
        [&](const target::SidebarRow& x) {
            if (c.button == Button::left) activate_tree(m, x.index);
            else if (c.button == Button::right) m.overlay = overlay::TreeMenu{m.pointer.position(), x.index};
        },
        [&](const target::SidebarFilter&) { if (c.button == Button::left) start_tree_filter(m); },
        [&](const target::PageAction& x) {
            select_window(m, x.window);
            const Window* pw = window(m, x.window);
            const auto page_cmds = pw && pw->buffer.name == "Settings" ? std::vector<Command>{Command::open_config}
                                                                       : welcome_commands();
            if (x.index < page_cmds.size()) cmds.push_back(run(m, page_cmds[x.index]));
        },
        [&](const target::PageSetting& x) {
            select_window(m, x.window);
            apply_setting(m, x.index, x.option);
        },
        [&](const target::PageTab& x) {
            select_window(m, x.window);
            show_settings_tab(m, x.index);
        },
        [&](const target::ChooserOption& x) {
            if (std::holds_alternative<overlay::Onboarding>(m.overlay)) choose_setup(m, x.index);
            else if (std::holds_alternative<overlay::QuitPrompt>(m.overlay)) {
                if (x.index == 1) cmds.push_back(run(m, Command::quit));
                else m.overlay = overlay::None{};
            }
        },
        [&](const target::PageRecent& x) {
            select_window(m, x.window);
            const auto files = welcome_recent(m);
            if (Window* w = window(m, x.window); w && x.index < files.size()) show(m, *w, *files[x.index]);
        },
        [&](const target::MenuItem& x) { cmds.push_back(activate_menu(m, x.menu, x.item)); },
        [&](const target::Tab& x) {
            if (c.button == Button::middle) {   // close that tab, staying where you are
                if (m.tabs.close_at(x.index)) { sync_tab_layout(m); message(m, eemacs::core::tab_message(m.tabs, beginner(m))); }
            } else {
                m.tabs.select(x.index);
                sync_tab_layout(m);
            }
        },
        [&](const target::TabClose& x) {
            if (m.tabs.close_at(x.index)) { sync_tab_layout(m); message(m, eemacs::core::tab_message(m.tabs, beginner(m))); }
        },
        [&](const target::TabNew&) { cmds.push_back(run(m, Command::new_tab)); },
        [&](const target::BufferTab& x) {
            select_window(m, x.window);
            Window* w = window(m, x.window);
            if (!w || !w->tabs || x.index >= w->tabs->size()) return;
            if (const Buffer* b = buffer_named(m, (*w->tabs)[x.index].name)) show(m, *w, *b);
        },
        [&](const target::BufferTabClose& x) {
            Window* w = window(m, x.window);
            if (!w || !w->tabs || x.index >= w->tabs->size() || w->tabs->size() == 1) return;
            const bool was_current = w->current_tab == x.index;
            w->tabs->erase(w->tabs->begin() + x.index);
            if (was_current) {
                const auto next = std::min<std::size_t>(x.index, w->tabs->size() - 1);
                if (const Buffer* b = buffer_named(m, (*w->tabs)[next].name)) show(m, *w, *b);
            } else if (w->current_tab > x.index) {
                --w->current_tab;
            }
        },
        [&](const target::HeaderCrumb& x) {
            const Window* w = window(m, x.window);
            if (!w) return;
            if (x.index < w->buffer.dirs.size()) {
                std::string path;
                for (std::size_t i = 0; i <= x.index; ++i) path += w->buffer.dirs[i] + "/";
                message(m, "dired " + path + " (UI demo)", echo::Severity::hint);
            } else {
                message(m, "imenu: jump to a definition in " + w->buffer.name + " (UI demo)", echo::Severity::hint);
            }
        },
        [&](const target::ModeLineSeg& x) {
            Window* w = window(m, x.window);
            if (!w) return;
            switch (x.seg) {
                case ModeSeg::badge:      message(m, "Selected window " + std::to_string(w->number)); break;
                case ModeSeg::buffer:     cmds.push_back(run(m, Command::switch_buffer)); break;
                case ModeSeg::position:   cmds.push_back(run(m, Command::toggle_line_numbers)); break;
                case ModeSeg::diagnostics: cmds.push_back(run(m, Command::show_problems)); break;
                case ModeSeg::vc:         cmds.push_back(run(m, Command::magit_status)); break;
                case ModeSeg::modified:   message(m, w->buffer.readonly ? "Buffer is read-only" : "Wrote " + w->buffer.name); break;
                default: {
                    std::string title;
                    const std::string body = seg_help(*w, x.seg, title);
                    message(m, title + " \u2014 " + body, echo::Severity::hint);
                    break;
                }
            }
        },
        [&](const target::WhichKeyEntry& x) {
            const auto* wk = std::get_if<overlay::WhichKey>(&m.overlay);
            const std::string prefix = wk ? wk->prefix : "C-x";
            const auto map = eemacs::core::prefix_map(prefix);
            m.keys.clear();
            m.overlay = overlay::None{};
            if (x.index >= map.size()) return;
            const auto& b = map[x.index];
            const std::string seq = prefix + " " + std::string(b.key);
            if (b.command) cmds.push_back(run(m, *b.command));
            else if (!eemacs::core::prefix_map(seq).empty()) {   // a nested prefix: show what follows it
                m.keys = seq + "-";
                m.overlay = overlay::WhichKey{seq};
            }
        },
        [&](const target::TransientSuffix& x) {
            int i = 0;
            for (const auto& g : magit_groups())
                for (const auto& s : g.suffixes) {
                    if (i++ != x.index) continue;
                    if (s.argument) {
                        auto&& flag = m.magit_args[static_cast<std::size_t>(*s.argument)];
                        flag = !flag;
                    } else {
                        m.overlay = overlay::None{};
                        message(m, "magit: " + std::string(s.description) + " (UI demo)");
                    }
                }
        },
        [&](const target::PopupItem& x) {
            if (x.index < corfu_items().size())
                message(m, "Inserted \u2018" + corfu_items()[x.index].label + "\u2019");
            m.overlay = overlay::None{};
        },
        [&](const target::Candidate& x) {
            if (!m.minibuffer) return;
            m.minibuffer->selected = x.index;
            if (c.count >= 2) cmds.push_back(accept(m));
        },
        [&](const target::EchoArea&) { message(m, "*Messages* (UI demo)", echo::Severity::hint); },
        [&](const target::HostChip&) {},
        [](const auto&) {},
    }, c.at.target);
}

// ── drag ─────────────────────────────────────────────────────────────────

void on_drag(Model& m, const gesture::Drag& d) {
    std::visit(overloaded{
        [&](grab::Select& s) {
            Window* w = window(m, s.window);
            if (!w) return;
            const Text& txt = *w->vp.text;
            const Cell local = d.origin_local();
            // autoscroll while dragging past the edge
            if (d.phase == gesture::Phase::move) {
                if (local.y < 0) w->vp.top = std::max(0, w->vp.top - 1);
                else if (local.y >= d.origin.size.h) w->vp.top = std::min(txt.line_count() - 1, w->vp.top + 1);
            }
            const Pos pos = TextArea::pos_at(txt, w->vp.top, w->vp.hscroll,
                                             {std::holds_alternative<target::Gutter>(d.origin.target) ? 0 : local.x,
                                              std::clamp(local.y, -1, d.origin.size.h)});
            switch (s.count) {
            case 1: w->vp.mark = s.anchor; w->vp.point = pos; break;
            case 2: {
                const Range r = word_at(txt, pos);
                if (pos < s.word.beg) { w->vp.mark = s.word.end; w->vp.point = r.beg; }
                else                  { w->vp.mark = s.word.beg; w->vp.point = r.end; }
                break;
            }
            default: {
                const Range r = line_range(txt, s.anchor.line, pos.line);
                const bool up = pos.line < s.anchor.line;
                w->vp.mark = up ? r.end : r.beg;
                w->vp.point = up ? r.beg : r.end;
                break;
            }
            }
            if (d.phase == gesture::Phase::end && w->vp.mark == w->vp.point) w->vp.mark.reset();
        },
        [&](grab::Seam& s) {
            Split* sp = find_split(m.tree.root, s.split);
            const auto rect = maya::hit_rect(encode(target::Split{s.split}));
            if (!sp || !rect) return;
            const int now = s.axis == Axis::row ? d.to.x : d.to.y;
            const int dividers = s.axis == Axis::row ? static_cast<int>(sp->children.size()) - 1 : 0;
            const int extent = (s.axis == Axis::row ? rect->w : rect->h) - dividers;
            nudge(*sp, s.index, now - s.last, extent);
            s.last = now;
        },
        [&](grab::Thumb& t) {
            Window* w = window(m, t.window);
            if (!w) return;
            w->vp.top = ScrollBar::top_for(d.origin_local().y, w->vp.text->line_count(), d.origin.size.h);
            follow_view(*w, d.origin.size.h);
        },
        [](grab::None&) {},
    }, m.grab);
    if (d.phase == gesture::Phase::end) m.grab = grab::None{};
}

// ── wheel ────────────────────────────────────────────────────────────────

void on_wheel(Model& m, const gesture::Wheel& wh) {
    if (!wh.over) return;
    const Target& t = wh.over->target;
    const int dir = wh.dy != 0 ? wh.dy : wh.dx;

    if (std::holds_alternative<target::SidebarRow>(t)) {
        const int n = static_cast<int>(visible_tree(m).size());
        m.sidebar_top = std::clamp(m.sidebar_top + dir * 3, 0, std::max(0, n - 4));
        return;
    }
    // a rendered page scrolls as a whole (the widget clamps to its height)
    if (const auto id = window_of(t))
        if (const Window* w = window(m, *id); w && w->buffer.name == "Settings") {
            m.page_top = std::clamp(m.page_top + dir * 3, 0, 200);
            return;
        }

    if (const auto c = as<target::Candidate>(std::optional<Target>(t)); c || std::holds_alternative<target::Minibuffer>(t)) {
        if (!m.minibuffer) return;
        auto& mb = *m.minibuffer;
        const int n = static_cast<int>(candidates(m).size());
        if (n == 0) return;
        mb.selected = std::clamp(mb.selected + dir, 0, n - 1);
        if (mb.selected < mb.offset) mb.offset = mb.selected;
        if (mb.selected >= mb.offset + 9) mb.offset = mb.selected - 8;
        return;
    }
    if (std::holds_alternative<target::PopupItem>(t)) {
        if (auto* c = std::get_if<overlay::Corfu>(&m.overlay)) {
            const int n = static_cast<int>(corfu_items().size());
            c->selected = std::clamp(c->selected + dir, 0, n - 1);
            if (c->selected < c->offset) c->offset = c->selected;
            if (c->selected >= c->offset + 7) c->offset = c->selected - 6;
        }
        return;
    }
    if (std::holds_alternative<target::Tab>(t) || std::holds_alternative<target::TabClose>(t)) {
        if (dir > 0) m.tabs.next(); else m.tabs.previous();
        sync_tab_layout(m);
        return;
    }
    if (const auto* bt = std::get_if<target::BufferTab>(&t)) {
        Window* w = window(m, bt->window);
        if (!w || !w->tabs || w->tabs->empty()) return;
        const int n = static_cast<int>(w->tabs->size());
        const int next = (w->current_tab + dir + n) % n;
        if (const Buffer* b = buffer_named(m, (*w->tabs)[static_cast<std::size_t>(next)].name)) show(m, *w, *b);
        return;
    }
    if (const auto id = window_of(t)) {
        Window* w = window(m, *id);
        if (!w) return;
        if (wh.dx != 0 || wh.mods.shift) scroll(*w, 0, 4 * dir);   // S-wheel: hscroll
        else scroll(*w, 3 * wh.dy, 0);
    }
}

// ── hover ────────────────────────────────────────────────────────────────

void on_hover(Model& m, const gesture::Hover& h) {
    const std::optional<Target> t = h.over ? std::optional<Target>(h.over->target) : std::nullopt;
    // menu tracking: with a menu open, hovering another title switches to it
    if (m.open_menu)
        if (const auto mt = as<target::MenuTitle>(t); mt && mt->menu != *m.open_menu) {
            m.open_menu = mt->menu;
            m.menu_sel.reset();
        }
    // help-echo on mode-line segments
    if (const auto seg = as<target::ModeLineSeg>(t)) {
        if (std::holds_alternative<overlay::None>(m.overlay) || std::holds_alternative<overlay::Help>(m.overlay))
            if (const Window* w = window(m, seg->window)) {
                std::string title;
                std::string body = seg_help(*w, seg->seg, title);
                const Cell p = m.pointer.position();
                m.overlay = overlay::Help{p, std::move(title), {std::move(body)}};
            }
    } else if (std::holds_alternative<overlay::Help>(m.overlay)) {
        m.overlay = overlay::None{};
    }
}

} // namespace

Cmd update(Model& m, Mouse mo) {
    Cmds cmds;
    for (const auto& g : m.pointer.feed(mo.ev, Clock::now()))
        std::visit(overloaded{
            [&](const gesture::Press& p) { on_press(m, p, cmds); },
            [&](const gesture::Click& c) { on_click(m, c, cmds); },
            [&](const gesture::Drag& d)  { on_drag(m, d); },
            [&](const gesture::Wheel& w) { on_wheel(m, w); },
            [&](const gesture::Hover& h) { on_hover(m, h); },
        }, g);

    // hover cards: a plain move rests on a word; any button or wheel drops the card
    if (mo.ev.kind == maya::MouseEventKind::Move && !m.pointer.captured()) {
        if (Cmd c = hover_moved(m); !c.is_none()) cmds.push_back(std::move(c));
    } else {
        clear_hover(m);
    }

    // OSC 22: show the real pointer shape (I-beam over text, resize over seams…)
    if (const Shape s = m.pointer.shape(); s != m.shape) {
        m.shape = s;
        cmds.push_back(Cmd(maya::osc(22, css_name(s))));
    }
    if (cmds.empty()) return {};
    if (cmds.size() == 1) return std::move(cmds.front());
    return Cmd::batch(std::move(cmds));
}

} // namespace demo
