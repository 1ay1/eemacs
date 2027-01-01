// eemacs::app — mouse. mayag turns the pointer into gestures against the laid-out
// tree; every gesture names a node, every node is a typed Target, and this
// file is an exhaustive visit over them.

#include "editor/backend.hpp"
#include "editor/reduce.hpp"
#include <eemacs/core/mouse.hpp>

namespace eemacs::app {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

[[nodiscard]] Range line_range(const Text& t, int a, int b) {
    if (a > b) std::swap(a, b);
    const int last = t.line_count() - 1;
    const Pos end = b < last ? Pos{b + 1, 0} : Pos{last, col_count(t.line(last))};
    return {{a, 0}, end};
}

[[nodiscard]] std::optional<WindowId> window_of(const Target& t) {
    return std::visit(overloaded{
        [](const target::TextArea& x) -> std::optional<WindowId> { return x.window; },
        [](const target::Cursor& x) -> std::optional<WindowId> { return x.window; },
        [](const target::Gutter& x) -> std::optional<WindowId> { return x.window; },
        [](const target::ScrollBar& x) -> std::optional<WindowId> { return x.window; },
        [](const target::SideBar& x) -> std::optional<WindowId> { return x.window; },
        [](const target::ModeLine& x) -> std::optional<WindowId> { return x.window; },
        [](const target::ModeLineSeg& x) -> std::optional<WindowId> { return x.window; },
        [](const target::FormatLinePart& x) -> std::optional<WindowId> { return x.window; },
        [](const target::HeaderCrumb& x) -> std::optional<WindowId> { return x.window; },
        [](const target::BufferTab& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageAction& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageRecent& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageSetting& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PageTab& x) -> std::optional<WindowId> { return x.window; },
        [](const target::PaneAct& x) -> std::optional<WindowId> { return x.window; },
        [](const target::AppAct& x) -> std::optional<WindowId> { return x.window; },
        [](const target::QuickFix& x) -> std::optional<WindowId> { return x.window; },
        [](const target::StickyLine& x) -> std::optional<WindowId> { return x.window; },
        [](const target::Minimap& x) -> std::optional<WindowId> { return x.window; },
        [](const auto&) -> std::optional<WindowId> { return std::nullopt; },
    }, t);
}

/// Close the open menu-bar menu, the frame's or one Lisp added.
void close_menu(Model& m) {
    m.open_menu.reset();
    m.menu_sel.reset();
    if (m.lisp_menu_title && g_engine) g_engine->post(eemacs::core::mouse::menu_close());
    m.lisp_menu_title.reset();
}

/// Open the menu under a menu-bar title.
void show_menu(Model& m, MenuId id) {
    close_menu(m);
    m.menu_scroll->offset = {};
    const auto n = std::to_underlying(id);
    if (n < kLispMenuBarFirst || n >= kLispMenuBarFirst + 32 || !m.snapshot || !g_engine) {
        m.open_menu = id;
        return;
    }
    // one Lisp added: Lisp opens it
    if (const std::size_t i = n - kLispMenuBarFirst; i < m.snapshot->menu_bar_extras.size()) {
        g_engine->post(eemacs::core::mouse::menu_bar_open(m.snapshot->menu_bar_extras[i].first));
        m.lisp_menu_title = id;
    }
}

void close_transients_for(Model& m, const Target& t) {
    if (!std::holds_alternative<target::MenuTitle>(t) && !std::holds_alternative<target::MenuItem>(t)) {
        m.open_menu.reset();
        m.menu_sel.reset();
    }
    if (std::holds_alternative<overlay::Corfu>(m.overlay) && !std::holds_alternative<target::PopupItem>(t))
        m.overlay = overlay::None{};
    if (std::holds_alternative<overlay::Eldoc>(m.overlay)) m.overlay = overlay::None{};
}

} // namespace

// ── press: point, grabs, menus ───────────────────────────────────────────
Cmd update(Model& m, const Press& p) {
    clear_hover(m);
    const auto t = decode(p.g.node);
    if (!t) return {};
    close_transients_for(m, *t);
    m.grab = grab::None{};
    // a press outside the panel hands the keys back to the file (the filter stays shown)
    if (m.tree_filter && !std::holds_alternative<target::SidebarRow>(*t) && !std::holds_alternative<target::SidebarFilter>(*t))
        m.tree_filter->typing = false;
    std::visit(overloaded{
        [&](const target::SidebarRow& x) {
            if (p.g.button == mayag::MouseButton::right) m.overlay = overlay::TreeMenu{x.index};
        },
        [&](const target::SidebarGround&) {   // beside the rows: the project's own folder
            if (p.g.button == mayag::MouseButton::right && g_project) m.overlay = overlay::TreeMenu{-1};
        },
        [&](const target::TextArea& x) {
            m.selected = x.window;
            Window* w = window(m, x.window);
            if (!w) return;
            if (p.g.button == mayag::MouseButton::right) { m.overlay = overlay::Context{}; return; }
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, p.g.local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
            if (p.g.button == mayag::MouseButton::middle) {
                w->vp.point = pos;
                message(m, "mouse-2: yank at click (widget bench)", echo::Severity::hint);
                return;
            }
            w->vp.point = pos;
            w->vp.mark.reset();
            m.grab = grab::Select{x.window, pos};
        },
        [&](const target::Gutter& x) {
            m.selected = x.window;
            Window* w = window(m, x.window);
            if (!w) return;
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, p.g.local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
            if (p.g.button == mayag::MouseButton::right && change_kind_at(m, x.window, pos.line)) {   // its menu
                clear_hover(m);
                m.overlay = overlay::ChangeMenu{x.window, pos.line};
                return;
            }
            const Range r = line_range(*w->vp.text, pos.line, pos.line);
            w->vp.mark = r.beg;
            w->vp.point = r.end;
            m.grab = grab::Select{x.window, r.beg};
        },
        [&](const target::SideBar& x) {
            if (Window* w = window(m, x.window)) TextArea::drag_side_bar(w->vp, p.g.local.x, m.look);
            m.grab = grab::Thumb{x.window, true};
        },
        [&](const target::ScrollBar& x) {
            Window* w = window(m, x.window);
            if (!w) return;
            const auto bar = ScrollBar{.look = m.look, .total_lines = w->vp.text->line_count(),
                                       .height_px = TextArea::view_height(w->vp)};
            w->vp.pos = eemacs::core::LineScroll::at_progress(bar.progress_for(p.g.local.y), bar.total_lines, m.look.line_h);
            m.grab = grab::Thumb{x.window};
        },
        [&](const target::Minimap& x) {
            Window* w = window(m, x.window);
            if (!w) return;
            const int lines = w->vp.text->line_count();
            const float vh = TextArea::view_height(w->vp);
            const double top = Minimap::top_for(p.g.local.y, lines, vh / m.look.line_h, vh);
            w->vp.pos.to(static_cast<int>(top), lines, static_cast<float>(top - static_cast<int>(top)) * m.look.line_h);
            m.grab = grab::Thumb{x.window, false, true};
        },
        [&](const target::Divider& x) {
            const Split* sp = find_split(m.tree, x.split);
            m.grab = grab::Seam{x.split, x.index, sp ? sp->axis : Axis::row};
        },
        [&](const target::PanelEdge&) { m.grab = grab::PanelEdge{sidebar_width_of(m)}; },
        [&](const target::ModeLine& x) {
            m.selected = x.window;
            if (const auto s = seam_below(m.tree, x.window)) m.grab = grab::Seam{s->split, s->index, Axis::column};
        },
        [&](const target::MenuTitle& x) {
            // clicked again: closed, unless it only just opened under the pointer
            const bool open = m.open_menu == x.menu || (m.lisp_menu_title == x.menu && m.snapshot && m.snapshot->lisp_menu);
            if (!open) show_menu(m, x.menu);
            else if (!m.menu_hovered) close_menu(m);
            m.menu_hovered = false;
        },
        [](const auto&) {},
    }, *t);
    return {};
}

// ── click: press + release on the same node, with a count ────────────────
Cmd update(Model& m, const Click& c) {
    const auto t = decode(c.g.node);
    if (!t) return {};
    const bool middle = c.g.button == mayag::MouseButton::middle;
    return std::visit(overloaded{
        [&](const target::TextArea& x) -> Cmd {
            Window* w = window(m, x.window);
            if (!w || c.g.button != mayag::MouseButton::left) return {};
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, c.g.local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
            if (c.g.count == 2) {
                const Range r = word_at(*w->vp.text, pos);
                w->vp.mark = r.beg;
                w->vp.point = r.end;
            } else if (c.g.count >= 3) {
                const Range r = line_range(*w->vp.text, pos.line, pos.line);
                w->vp.mark = r.beg;
                w->vp.point = r.end;
            }
            return {};
        },
        [&](const target::CommandSearch&) { return run(m, Command::execute_command); },
        [&](const target::SidebarFilter& x) -> Cmd {
            if (c.g.button != mayag::MouseButton::left) return {};
            // the button opens the filter and closes it again; a click in its line gives it the keys
            if (x.line == 0 && m.tree_filter) stop_tree_filter(m);
            else start_tree_filter(m);
            return {};
        },
        [&](const target::SidebarRow& x) -> Cmd {
            if (c.g.button != mayag::MouseButton::left) return {};   // right-click opened the menu on press
            // the keys stay with the panel, on the row clicked (the arrows go on from it, F2 renames it);
            // a file clicked twice opens to stay, and they are its
            const auto rows = visible_tree(m);
            const bool dir = !m.tree_filter && x.index < rows.size() && project_tree()[static_cast<std::size_t>(rows[x.index])].dir;
            if (!m.tree_filter && x.index < rows.size() && (dir || c.g.count < 2)) m.tree_cursor = static_cast<int>(x.index);
            else m.tree_cursor.reset();
            activate_tree(m, x.index);
            return {};
        },
        [&](const target::Backdrop&) -> Cmd {
            if (m.minibuffer) m.minibuffer.reset();   // the chooser is modal: its backdrop does nothing
            else if (m.snapshot && m.snapshot->minibuffer && g_engine)
                g_engine->post("(when (active-minibuffer-window) (abort-minibuffers))");
            return {};
        },
        [&](const target::PageAction& x) -> Cmd {
            m.selected = x.window;
            const Window* w = window(m, x.window);
            const auto cmds = page_commands(m, w ? std::string_view(w->buffer.name) : std::string_view("Welcome"));
            return x.index < cmds.size() ? run(m, cmds[x.index]) : Cmd{};
        },
        [&](const target::PageSetting& x) -> Cmd {
            m.selected = x.window;
            apply_setting(m, x.index, x.option);
            return {};
        },
        [&](const target::PageTab& x) -> Cmd {
            m.selected = x.window;
            if (const Window* w = window(m, x.window); w && w->buffer.name == "Extensions") {
                if (g_engine) g_engine->post("(eemacs-ext-set-filter " + std::to_string(x.index) + ")");
                return {};
            }
            show_settings_tab(m, x.index);
            return {};
        },
        [&](const target::ChooserOption& x) -> Cmd {
            if (std::holds_alternative<overlay::Onboarding>(m.overlay)) choose_setup(m, x.index);
            else if (std::holds_alternative<overlay::QuitPrompt>(m.overlay)) {
                if (x.index == 1) return run(m, Command::quit);
                m.overlay = overlay::None{};
            }
            return {};
        },
        [&](const target::PageRecent& x) -> Cmd {
            m.selected = x.window;
            if (m.snapshot && g_engine) {   // a recent file: Lisp visits it
                if (x.index < m.snapshot->recent.size()) {
                    std::string path;
                    for (const char ch : m.snapshot->recent[x.index]) {
                        if (ch == '"' || ch == '\\') path += '\\';
                        path += ch;
                    }
                    g_engine->post("(eemacs-open-from-panel \"" + path + "\")");
                }
                return {};
            }
            const auto files = welcome_recent(m);
            if (Window* w = window(m, x.window); w && x.index < files.size()) show(*w, *files[x.index]);
            return {};
        },
        [&](const target::MenuItem& x) -> Cmd {
            if (x.menu == kLispMenu) {   // Lisp's menu: it runs (or opens the submenu)
                if (g_engine) g_engine->post(eemacs::core::mouse::menu_choose(x.item));
                m.menu_sel.reset();
                return {};
            }
            if (x.menu == kChangeMenu) return activate_change_menu(m, x.item);
            if (x.menu == kTreeMenu) {
                const auto* tm = std::get_if<overlay::TreeMenu>(&m.overlay);
                return tm ? activate_tree_menu(m, tm->row, x.item) : Cmd{};
            }
            return activate_menu(m, x.menu, x.item);
        },
        [&](const target::Tab& x) -> Cmd {
            if (middle) {   // close that tab, staying where you are
                if (m.tabs.close_at(x.index)) { sync_tab_layout(m); message(m, eemacs::core::tab_message(m.tabs, beginner(m))); }
                return {};
            }
            m.tabs.select(x.index);
            sync_tab_layout(m);
            return {};
        },
        [&](const target::TabClose& x) -> Cmd {
            if (m.tabs.close_at(x.index)) { sync_tab_layout(m); message(m, eemacs::core::tab_message(m.tabs, beginner(m))); }
            return {};
        },
        [&](const target::TabNew&) { return run(m, Command::new_tab); },
        [&](const target::BufferTab& x) -> Cmd {
            m.selected = x.window;
            Window* w = window(m, x.window);
            if (!w || !w->tabs || x.index >= w->tabs->size()) return {};
            if (const Buffer* b = buffer_named(m, (*w->tabs)[x.index].name)) show(*w, *b);
            return {};
        },
        [&](const target::BufferTabClose& x) -> Cmd {
            Window* w = window(m, x.window);
            if (!w || !w->tabs || x.index >= w->tabs->size() || w->tabs->size() == 1) return {};
            const bool was_current = w->current_tab == x.index;
            w->tabs->erase(w->tabs->begin() + x.index);
            if (was_current) {
                const auto next = std::min<std::size_t>(x.index, w->tabs->size() - 1);
                if (const Buffer* b = buffer_named(m, (*w->tabs)[next].name)) show(*w, *b);
            } else if (w->current_tab > x.index) {
                --w->current_tab;
            }
            return {};
        },
        [&](const target::HeaderCrumb& x) -> Cmd {
            const Window* w = window(m, x.window);
            if (!w) return {};
            if (x.index < w->buffer.dirs.size()) {
                std::string path;
                for (std::size_t i = 0; i <= x.index; ++i) path += w->buffer.dirs[i] + "/";
                message(m, "dired " + path + " (widget bench)", echo::Severity::hint);
            } else {
                message(m, "imenu: jump to a definition in " + w->buffer.name + " (widget bench)", echo::Severity::hint);
            }
            return {};
        },
        [&](const target::ModeLineSeg& x) -> Cmd {
            m.selected = x.window;
            switch (x.seg) {
                case ModeSeg::buffer:      return run(m, Command::switch_buffer);
                case ModeSeg::position:    return run(m, Command::toggle_line_numbers);
                case ModeSeg::vc:          return run(m, Command::magit_status);
                case ModeSeg::major_mode:  message(m, "describe-mode (widget bench)", echo::Severity::hint); return {};
                case ModeSeg::diagnostics: return run(m, Command::show_problems);
                default: return {};
            }
        },
        [&](const target::Divider& x) -> Cmd {
            if (c.g.count >= 2)
                if (Split* s = find_split(m.tree, x.split)) {
                    balance(*s);
                    send_pane_sizes(m, x.split);
                }
            return {};
        },
        [&](const target::PanelEdge&) -> Cmd {
            if (c.g.count >= 2) m.prefs.panel_px = 0;   // back to the width Settings says
            return {};
        },
        [&](const target::WhichKeyEntry& x) -> Cmd {
            const auto* wk = std::get_if<overlay::WhichKey>(&m.overlay);
            const std::string prefix = wk ? wk->prefix : "C-x";
            const auto map = eemacs::core::prefix_map(prefix);
            m.keys.clear();
            m.overlay = overlay::None{};
            if (x.index >= map.size()) return {};
            const auto& b = map[x.index];
            const std::string seq = prefix + " " + std::string(b.key);
            if (b.command) return run(m, *b.command);
            if (!eemacs::core::prefix_map(seq).empty()) {   // a nested prefix: show what follows it
                m.keys = seq;
                m.overlay = overlay::WhichKey{seq};
            }
            return {};
        },
        [&](const target::TransientSuffix& x) -> Cmd {
            int i = 0;
            for (const auto& g : magit_groups())
                for (const auto& s : g.suffixes) {
                    if (i++ != x.index) continue;
                    if (s.argument) {
                        const auto a = static_cast<std::size_t>(*s.argument);
                        m.magit_args[a] = !m.magit_args[a];
                    } else {
                        m.overlay = overlay::None{};
                        message(m, "magit: " + std::string(s.description) + " (widget bench)");
                    }
                }
            return {};
        },
        [&](const target::PopupItem& x) -> Cmd {
            if (x.index < corfu_items().size())
                message(m, "Inserted \u2018" + corfu_items()[x.index].label + "\u2019", echo::Severity::success);
            m.overlay = overlay::None{};
            return {};
        },
        [&](const target::Candidate& x) -> Cmd {
            if (!m.minibuffer) return {};
            m.minibuffer->selected = x.index;
            return c.g.count >= 2 ? accept(m) : Cmd{};
        },
        [&](const target::Minibuffer&) -> Cmd {
            if (m.minibuffer) m.minibuffer->cursor = col_count(m.minibuffer->input);
            return {};
        },
        [&](const auto&) -> Cmd { return {}; },
    }, *t);
}

// ── drag: the press's grab decides what moves ────────────────────────────
Cmd update(Model& m, const Drag& d) {
    std::visit(overloaded{
        [&](grab::Select& s) {
            Window* w = window(m, s.window);
            if (!w) return;
            const Pos pos = TextArea::pos_at(*w->vp.text, w->vp.pos, m.look, d.g.local, TextArea::shown(w->vp, m.look), TextArea::text_x(w->vp, m.look));
            w->vp.mark = s.anchor;
            w->vp.point = pos;
            // autoscroll past the edges
            const float vh = TextArea::view_height(w->vp);
            if (d.g.local.y < 0) TextArea::scroll(w->vp, -m.look.line_h, m.look);
            else if (d.g.local.y > vh) TextArea::scroll(w->vp, m.look.line_h, m.look);
        },
        [&](grab::PanelEdge& e) {
            // the edge follows the pointer: toward the windows widens the panel
            const float by = m.prefs.panel_side == 1 ? -d.g.travel.x() : d.g.travel.x();
            const float most = std::max(160.0f, m.size.x * 0.6f);
            m.prefs.panel_px = static_cast<int>(std::lround(std::clamp(e.from + by, 140.0f, most)));
        },
        [&](grab::Seam& s) {
            Split* sp = find_split(m.tree, s.split);
            if (!sp || !sp->extent || !sp->extent->ready()) return;
            const auto r = sp->extent->rect();
            const float now = s.axis == Axis::row ? d.g.travel.x() : d.g.travel.y();
            const float extent = s.axis == Axis::row ? r.size.x : r.size.y;
            nudge(*sp, s.index, now - s.last, extent, s.axis == Axis::row ? 160.0f : 90.0f);
            s.last = now;
        },
        [&](grab::Thumb& t) {
            Window* w = window(m, t.window);
            if (!w) return;
            if (t.sideways) { TextArea::drag_side_bar(w->vp, d.g.local.x, m.look); return; }
            if (t.minimap) {
                const int lines = w->vp.text->line_count();
                const float vh = TextArea::view_height(w->vp);
                const double top = Minimap::top_for(d.g.local.y, lines, vh / m.look.line_h, vh);
                w->vp.pos.to(static_cast<int>(top), lines, static_cast<float>(top - static_cast<int>(top)) * m.look.line_h);
                return;
            }
            const auto bar = ScrollBar{.look = m.look, .total_lines = w->vp.text->line_count(),
                                       .height_px = TextArea::view_height(w->vp)};
            w->vp.pos = eemacs::core::LineScroll::at_progress(bar.progress_for(d.g.local.y), bar.total_lines, m.look.line_h);
        },
        [](grab::Column&) {},   // (the engine's: its cursors are Lisp's)
        [](grab::None&) {},
    }, m.grab);
    return {};
}

// ── wheel: whatever is under the pointer scrolls ─────────────────────────
Cmd update(Model& m, const Wheel& wh) {
    clear_hover(m);
    const auto t = decode(wh.g.node);
    if (!t) return {};
    const int dir = wh.g.delta.y > 0 ? -1 : wh.g.delta.y < 0 ? 1 : 0;
    if (theme_menu_wheel(m, t, dir * 3)) return {};   // Settings' theme dropdown: its list
    if (std::holds_alternative<target::Candidate>(*t) || std::holds_alternative<target::Minibuffer>(*t)) {
        if (!m.minibuffer || dir == 0) return {};
        auto& mb = *m.minibuffer;
        const int n = static_cast<int>(candidates(m).size());
        if (n == 0) return {};
        mb.selected = std::clamp(mb.selected + dir, 0, n - 1);
        if (mb.selected < mb.offset) mb.offset = mb.selected;
        if (mb.selected >= mb.offset + 10) mb.offset = mb.selected - 9;
        return {};
    }
    if (std::holds_alternative<target::PopupItem>(*t)) {
        if (auto* c = std::get_if<overlay::Corfu>(&m.overlay); c && dir != 0) {
            const int n = static_cast<int>(corfu_items().size());
            c->selected = std::clamp(c->selected + dir, 0, n - 1);
            if (c->selected < c->offset) c->offset = c->selected;
            if (c->selected >= c->offset + 8) c->offset = c->selected - 7;
        }
        return {};
    }
    if (std::holds_alternative<target::MenuItem>(*t)) {
        m.menu_scroll->scroll_by(wh.g.delta);
        return {};
    }
    if (const auto* a = std::get_if<target::Act>(&*t); a && a->what >= Do::panel_row) {
        m.panel_scroll->scroll_by(wh.g.delta);
        return {};
    }
    if (std::holds_alternative<target::SidebarRow>(*t) || std::holds_alternative<target::SidebarGround>(*t)) {
        m.sidebar_scroll->scroll_by(wh.g.delta);
        return {};
    }
    if (std::holds_alternative<target::Tab>(*t) && dir != 0) {
        if (dir > 0) m.tabs.next(); else m.tabs.previous();
        sync_tab_layout(m);
        return {};
    }
    if (on_engine(m)) return {};   // the engine's text is scrolled by engine_wheel (Lisp is told)
    if (const auto id = window_of(*t)) {
        if (Window* w = window(m, *id)) {
            // a page scrolls its ScrollState in pixels; code moves its line position (exact in any file)
            if (is_page(w->buffer.name)) w->vp.scroll->scroll_by(wh.g.delta);
            else TextArea::scroll(w->vp, -wh.g.delta.y, m.look);
            if (std::holds_alternative<overlay::Corfu>(m.overlay)) m.overlay = overlay::None{};
        }
    }
    return {};
}

// ── hover enter: menu tracking ───────────────────────────────────────────
Cmd update(Model& m, const Enter& e) {
    try_theme_under(m, decode(e.node));   // Settings: the theme under the pointer is tried on
    const auto open = m.open_menu ? m.open_menu : m.snapshot && m.snapshot->lisp_menu ? m.lisp_menu_title : std::nullopt;
    if (const auto mt = as<target::MenuTitle>(decode(e.node)); open && mt && mt->menu != *open) {
        show_menu(m, mt->menu);
        m.menu_hovered = true;
    }
    return {};
}

// ── a click outside an overlay closes it ─────────────────────────────────
Cmd update(Model& m, const Dismissed& d) {
    const auto p = as<target::Popup>(decode(d.node));
    if (!p) return {};
    switch (p->layer) {
        case Layer::menu:
        case Layer::context_menu:
            m.open_menu.reset();
            m.menu_sel.reset();
            if (p->layer == Layer::context_menu) m.overlay = overlay::None{};
            if (m.snapshot && m.snapshot->lisp_menu && g_engine) g_engine->post(eemacs::core::mouse::menu_close());
            break;
        case Layer::palette:
            m.minibuffer.reset();
            // Lisp's prompt: gone with the click, which then does what it was aimed at
            if (m.snapshot && m.snapshot->minibuffer && g_engine) g_engine->post("(when (active-minibuffer-window) (abort-minibuffers))");
            break;
        case Layer::completion:
            m.overlay = overlay::None{};
            if (m.snapshot && m.snapshot->popup && g_engine) g_engine->post("(when (fboundp 'eemacs-popup-close) (eemacs-popup-close))");
            break;
        case Layer::which_key:
        case Layer::transient:
            m.keys.clear();
            m.overlay = overlay::None{};
            // a prefix waiting for its next key: the click ends it, as Escape would
            if (on_engine(m) && g_engine)
                if (const auto quit = eemacs::core::Key::parse("C-g")) g_engine->send(*quit);
            break;
        case Layer::dropdown: stop_theme_browse(m); break;   // a click beside the theme list closes it
        default:                  m.overlay = overlay::None{}; break;
    }
    return {};
}

} // namespace eemacs::app
