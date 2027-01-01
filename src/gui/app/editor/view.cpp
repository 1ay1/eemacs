// eemacs::app — view: the Model projected into the widget tree.

#include "editor/reduce.hpp"

#include <format>

#include <eemacs/core/remote.hpp>
#include <eemacs/core/palette.hpp>

#include "editor/backend.hpp"
#include "editor/terminal.hpp"
#include "editor/players.hpp"
#include "editor/previews.hpp"
#include "editor/web.hpp"

namespace eemacs::app {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

[[nodiscard]] std::string prompt_for(const Model& m, Reading r) {
    const bool easy = beginner(m);
    switch (r) {
        case Reading::command: return easy ? "Run" : "M-x";
        case Reading::buffer:  return easy ? "Go to file" : "Switch to buffer";
        case Reading::theme:   return easy ? "Theme" : "Load theme";
        case Reading::file:    return easy ? "Open" : "Find file in project";
        case Reading::problem: return easy ? "Problems" : "Flymake diagnostics";
    }
    return ">";
}

[[nodiscard]] EchoState echo_state(const Model& m) {
    if (!m.minibuffer || beginner(m)) return m.echo;   // beginners get the floating palette
    const auto& mb = *m.minibuffer;
    auto cands = candidates(m);
    const int n = static_cast<int>(cands.size());
    return echo::Prompt{
        .minibuffer = Minibuffer{
            .prompt = prompt_for(m, mb.reading),
            .input = mb.input,
            .cursor = mb.cursor,
            .default_value = mb.reading == Reading::buffer && !beginner(m) ? std::optional<std::string>("*scratch*")
                                                                          : std::nullopt,
            .count = std::to_string(n ? mb.selected + 1 : 0) + "/" + std::to_string(n),
        },
        .completions = Completions{.candidates = std::move(cands), .selected = mb.selected, .offset = mb.offset, .rows = 10},
    };
}

} // namespace

Palette palette_of(const Model& m) {
    const auto& mb = *m.minibuffer;
    auto cands = candidates(m);
    const int n = static_cast<int>(cands.size());
    const auto txt = eemacs::core::palette_text(static_cast<eemacs::core::PaletteFor>(mb.reading));
    return Palette{
        .input = mb.input,
        .cursor = mb.cursor,
        .placeholder = std::string(txt.placeholder),
        .count = eemacs::core::result_count(n),
        .hint = std::string(txt.hint),
        .action = std::string(txt.action),
        .list = Completions{.candidates = std::move(cands), .selected = mb.selected, .offset = mb.offset, .rows = 10},
    };
}

Frame frame(const Model& m) {
    Frame f;
    f.theme = &current_theme(m);
    f.plain = beginner(m);
    f.prefs = look_prefs(m);
    const auto titles = menu_titles(m);
    std::vector<std::string> all_titles{titles.begin(), titles.end()};
    std::vector<MenuId> title_ids;
    for (std::size_t i = 0; i < titles.size(); ++i) title_ids.push_back(MenuId{static_cast<std::uint8_t>(i)});
    // menus Lisp adds (a major mode's, easy-menu-define in init.el) follow the stock ones
    // ... before Help, which Emacs keeps last (menu-bar-final-items)
    if (m.snapshot) {
        const auto at = static_cast<std::ptrdiff_t>(!all_titles.empty() && all_titles.back() == "Help" ? all_titles.size() - 1
                                                                                                    : all_titles.size());
        for (std::size_t i = 0; i < m.snapshot->menu_bar_extras.size() && i < 32; ++i) {
            all_titles.insert(all_titles.begin() + at + static_cast<std::ptrdiff_t>(i), m.snapshot->menu_bar_extras[i].second);
            title_ids.insert(title_ids.begin() + at + static_cast<std::ptrdiff_t>(i),
                             MenuId{static_cast<std::uint8_t>(kLispMenuBarFirst + i)});
        }
    }
    if (m.prefs.menu_bar)
    f.menu_bar = MenuBar{
        .titles = std::move(all_titles),
        .ids = std::move(title_ids),
        .open = m.snapshot && m.snapshot->lisp_menu && m.lisp_menu_title ? m.lisp_menu_title : m.open_menu,
        .status = beginner(m) ? std::string() : std::string(f.theme->name),
        .search_keys = keys_for(m, Command::execute_command),
        .search_hint = beginner(m) ? "Search commands…" : "Search commands",
        .search = look_opt(m, eemacs::core::Setting::command_search) != 0,
    };
    // Workspaces are an Emacs power tool: beginners see the bar once they
    // have a second one.
    if (show_tab_bar(m)) f.tab_bar = TabBar{.tabs = m.tabs.names, .current = m.tabs.current};
    const bool lisp_panel = m.sidebar && m.panel != "files" && m.snapshot && m.snapshot->panel && m.snapshot->panel->kind == m.panel;
    if (lisp_panel) f.panel = SidePanel{.panel = *m.snapshot->panel, .scroll = m.panel_scroll};
    else if (m.sidebar) f.sidebar = sidebar_of(m);

    f.windows.root = m.tree;
    for (const auto& cf : m.child_frames) {
        Frame::ChildFrame out{cf.window, cf.left, cf.top, cf.width, cf.height, cf.border};
        // over the window Lisp meant, at its cell offset from that window's
        // text (its gutter, margins and header are the GUI's own pixels); the
        // popup's own text then lines up with the buffer's columns
        if (const Window* aw = cf.anchor ? find_window(m.tree, WindowId{static_cast<std::uint16_t>(cf.anchor)}) : nullptr) {
            out.over = aw->id;
            const float frac = aw->vp.pos.frac;
            // rows count from Lisp's window-start; the GUI may have scrolled on its own
            int lisp_top = aw->vp.pos.top;
            if (m.snapshot)
                if (const auto* v = m.snapshot->window(cf.anchor)) lisp_top = v->start_line;
            // the popup's own body is [gutter][padding][text]: its text column
            // lands on the buffer column Lisp placed it at
            const float own_gutter = Gutter{.look = m.look, .numbers = LineNumbers::off}.px_width();
            out.at = mayag::Vec2{TextArea::text_x(aw->vp, m.look) - TextArea::kTextX - own_gutter + static_cast<float>(cf.dx) * m.look.cell_w,
                                 static_cast<float>(cf.dy + lisp_top - aw->vp.pos.top) * m.look.line_h - frac};
        }
        f.child_frames.push_back(std::move(out));
    }
    int n = 1;
    std::optional<FrameStatus> status;
    for_each_window(f.windows.root, [&](Window& w) {
        w.selected = w.id == m.selected;
        // a tab on its way elsewhere is faint where it was
        if (m.tab_drag && m.tab_drag->moved && m.tab_drag->path.empty() && w.id == m.tab_drag->window && w.tabs)
            for (std::size_t i = 0; i < w.tabs->size(); ++i)
                if ((*w.tabs)[i].name == m.tab_drag->name) w.lifted_tab = static_cast<int>(i);
        if (w.app_buffer) {
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
        }
        if (w.lisp_numbers) w.display.numbers = *w.lisp_numbers;
        if (w.no_trailing) w.display.trailing_whitespace = false;
        if (w.app_buffer && w.caret == Look::Caret::none) w.display.hl_line = false;   // no cursor (a game's board): no line it is on
        w.number = n++;
        if (beginner(m) && on_engine(m) && w.tabs && w.panel) w.tab_buttons = TabLine::Buttons{.terminal = true};
        else if (beginner(m) && on_engine(m) && w.tabs && w.buffer.name != "*Debug Console*")   // every pane, as in Zed: tabs stay put when focus moves
            w.tab_buttons = TabLine::Buttons{m.snapshot && m.snapshot->can_go_back, m.snapshot && m.snapshot->can_go_forward, false, w.preview_offer};
        w.recording = m.macro && w.selected ? std::optional<std::string>("Def") : std::nullopt;
        if (w.buffer.name == "Welcome") w.page = welcome_page(m);
        else if (w.buffer.name == "Settings") w.page = settings_page(m);
        else if (w.buffer.name == "Extensions" && on_engine(m)) w.page = extensions_page(m);
        if (w.markdown && m.snapshot && w.buffer.name.starts_with("Preview: ")) {   // beside its text it goes where that is scrolled
            const Window* from = nullptr;
            for_each_window(m.tree, [&](const Window& o) { if (!o.markdown && o.buffer.name == std::string_view(w.buffer.name).substr(9)) from = &o; });
            if (auto& d = *w.vp.doc; from && d.followed != from->vp.pos.top) {
                const int rows = static_cast<int>(TextArea::view_height(from->vp) / std::max(1.0f, m.look.line_h));
                const int lines = from->vp.text->line_count();
                if (std::exchange(d.followed, from->vp.pos.top) >= 0 || from->vp.pos.top > 0) {
                    d.goal = -1;
                    d.to_end = from->vp.pos.top > 0 && from->vp.pos.top + rows >= lines;
                    d.want = from->vp.pos.top;
                }
            }
        }
        previews_decorate(m, w);
        media_decorate(m, w);
        w.find_page.reset();
        if (w.buffer.name == "Find in Project" && m.snapshot && m.snapshot->find_page) w.find_page = FindPage{.state = m.snapshot->find_page};
        if (!terminal_of(m, w.id).empty()) terminal_decorate(m, w);   // a shell the window runs: drawn as a terminal
        if (!web_tab_of(m, w.id).empty()) web_decorate(m, w);             // a web page
        if (beginner(m)) {
            // the mode line speaks plainly: a language, not a list of packages
            w.buffer.major_mode = friendly_mode(w.buffer.major_mode);
            w.buffer.minor_modes.clear();
            if (w.recording) w.recording = "Rec";
        }
        // one status bar for the frame (Zed / VS Code) instead of one per pane;
        // unless asked for outright, it yields to a mode line the user's Lisp
        // made (doom-modeline, a mode-line-format in init.el), as D3 has it
        const bool own_line = w.lisp_mode_line.has_value() && m.prefs.status_bar == 0;
        if (frame_status_bar(m) && !own_line) {
            w.mode_line = false;
            if (w.selected) {
                status = FrameStatus{.window = w.id, .buffer = w.buffer, .point = w.vp.point,
                                     .page = w.page.has_value() || w.find_page.has_value() || w.markdown || w.picture || w.table || w.pages || w.web_view || is_terminal(w.buffer.name),   // a shell, a search or a web page has no problems or language to report
                                     .problems = look_opt(m, eemacs::core::Setting::status_problems) != 0,
                                     .position = look_opt(m, eemacs::core::Setting::status_position) != 0,
                                     .branch = look_opt(m, eemacs::core::Setting::status_branch) != 0,
                                     .language = look_opt(m, eemacs::core::Setting::status_language) != 0};
                if (w.picture && w.vp.doc->natural.x > 0) {
                    const auto& d = *w.vp.doc;
                    const double kb = static_cast<double>(d.bytes) / 1024;
                    status->note = std::format("{}{}{} \u00D7 {}  \u00B7  {}", d.format, d.format.empty() ? "" : "  \u00B7  ", std::lround(d.natural.x), std::lround(d.natural.y),
                                               kb < 1 ? std::format("{} bytes", d.bytes) : kb < 1024 ? std::format("{:.0f} KB", kb) : std::format("{:.1f} MB", kb / 1024));
                }
                // a terminal, Settings, a search: no file of the project, but still in it (the bar
                // doesn't go blank when the keys move to the terminal)
                if (status->page && !status->buffer.vc_branch && g_project) status->buffer.vc_branch = m.branch;
                if (w.vp.mark && *w.vp.mark != w.vp.point && w.vp.text) {
                    const Range r = Range{*w.vp.mark, w.vp.point}.ordered();
                    const Text& t = *w.vp.text;
                    const int last = std::min(r.end.line, t.line_count() - 1);
                    status->sel_lines = last - r.beg.line + 1;
                    if (status->sel_lines <= 200000) {   // (a newline is a character too)
                        long chars = 0;
                        for (int li = r.beg.line; li <= last; ++li) chars += (li == last ? r.end.col : col_count(t.line(li)) + 1) - (li == r.beg.line ? r.beg.col : 0);
                        status->sel_chars = static_cast<int>(std::clamp(chars, 0L, 2000000000L));
                    }
                    if (r.end.col == 0 && status->sel_lines > 1) --status->sel_lines;   // whole lines: the last one's start is not a line of it
                }
                if (w.vp.decorations.size() < 20000)
                    for (const auto& o : w.vp.decorations.all()) status->more_cursors += o.kind == eemacs::core::OverlayKind::cursor;
            }
        }
    });
    bool terminal_shown = false;
    for_each_window(m.tree, [&](const Window& w) { terminal_shown |= w.panel && is_terminal(w.buffer.name); });
    f.echo = EchoArea{.state = on_engine(m) ? engine_echo(m) : echo_state(m), .keys = pretty_keys(m.keys, key_style(m)), .status = std::move(status),
                      .dock = beginner(m) && on_engine(m) && look_opt(m, eemacs::core::Setting::dock_buttons) != 0 ? std::optional((!m.sidebar ? 0 : m.panel == "git" ? 2 : m.panel == "outline" ? 3 : m.panel == "debug" ? 4 : 1) + (terminal_shown ? 16 : 0) + (!terminal_shown && !m.term_waiting.empty() ? 32 : 0)) : std::nullopt,
                      .frame_w = m.size.x};
    if (const auto at = g_project ? eemacs::core::remote::place(g_project->root().string()) : std::nullopt) {
        using S = eemacs::core::remote::State;
        const S s = eemacs::core::remote::state(at->host);
        const bool trying = m.snapshot && m.snapshot->host_state == 1;
        f.echo.host = HostChip{.name = std::string(eemacs::core::remote::host_label(at->host)),
                               .state = s == S::up || (m.snapshot && m.snapshot->host_state == 0) ? HostState::up
                                      : s == S::connecting || trying ? HostState::connecting : HostState::lost};
    }
    if (m.minibuffer && beginner(m))
        f.floats.push_back({palette_of(m), anchor::Docked{}});
    if (auto p = engine_palette(m)) f.floats.push_back({std::move(*p), anchor::Docked{}});
    // Settings' theme dropdown, under its button
    if (auto tm = theme_menu(m)) f.floats.push_back({std::move(tm->first), anchor::Below{tm->second}});
    if (auto pop = engine_popup(m)) {
        // under the word being completed, its names in line with the letters typed: it
        // stays put as the word grows (34: the list's edge to its names), also under
        // the letters drawn before Lisp has them (ahead.cpp)
        int typed = col_count(m.snapshot->popup->typed);
        for (const auto& a : m.ahead) typed += a.text.empty() ? -1 : col_count(a.text);
        const float back = static_cast<float>(std::max(0, typed)) * m.look.cell_w + 34.0f;
        // over the line where a whole list wouldn't fit under it: decided by the longest it
        // can be, so it doesn't change sides as it gets shorter
        const auto it = m.text_rects.find(std::to_underlying(m.selected));
        const Window* w = find_window(m.tree, m.selected);
        if (it != m.text_rects.end() && w) {
            const mayag::Vec2 o = it->second.position.target(), on = TextArea::place(w->vp, m.look, w->vp.point);
            const float top = o.y + on.y, full = CompletionPopup::height(10) + 8;
            pop->above = top + m.look.line_h + full > m.size.y && top > full;
            pop->doc_room = m.size.x - (o.x + on.x - back) - pop->width() - 18;
        }
        const bool above = pop->above;
        f.floats.push_back({std::move(*pop), anchor::AtPoint{m.selected, back, above}});
    }
    // signature help: above the cursor (a completion popup goes below)
    if (m.snapshot && m.snapshot->signature && !m.minibuffer && std::holds_alternative<overlay::None>(m.overlay) &&
        m.snapshot->signature->window == std::to_underlying(m.selected) && !m.snapshot->signature->text.empty()) {
        const auto& sg = *m.snapshot->signature;
        // over the call's bracket, where it stays as the arguments are typed (a call
        // on several lines: over the start of the one the cursor is on)
        float shift = 0;
        if (const Window* w = find_window(m.tree, m.selected); w && sg.open.line >= 0 && sg.open.line < w->vp.text->line_count()) {
            const Pos p = w->vp.point;
            int col = sg.open.col;
            if (sg.open.line != p.line) {
                const auto s = w->vp.text->line(p.line);
                col = std::min(p.col, static_cast<int>(std::min(s.find_first_not_of(" \t"), s.size())));
            }
            shift = TextArea::place(w->vp, m.look, {p.line, col}).x - TextArea::place(w->vp, m.look, p).x;
        }
        // (the list of completions is over the line: no room for both, and it is what is being read)
        const bool covered = m.snapshot->popup && !f.floats.empty() && std::holds_alternative<CompletionPopup>(f.floats.back().popup) &&
                             std::get<CompletionPopup>(f.floats.back().popup).above;
        if (!covered)
            f.floats.push_back({Tooltip{.max_width = 640, .signature = sg.text, .active_beg = sg.active_beg, .active_end = sg.active_end},
                                anchor::AbovePoint{m.selected, shift}});
    }
    if (auto fb = engine_find_bar(m)) f.floats.push_back({std::move(*fb), anchor::OverWindow{m.selected}});
    if (auto tf = terminal_find_bar(m)) f.floats.push_back({std::move(tf->first), anchor::OverWindow{tf->second}});
    // a menu Lisp built (context-menu-mode): drawn natively, items from Lisp
    if (m.snapshot && m.snapshot->lisp_menu) {
        std::vector<menu::Entry> entries;
        for (const auto& it : *m.snapshot->lisp_menu) {
            using MI = eemacs::core::Snapshot::MenuItemView;
            if (it.kind == MI::Kind::separator) { entries.push_back(menu::Separator{}); continue; }
            const auto check = it.check == MI::Check::on ? menu::Check::on : it.check == MI::Check::off ? menu::Check::off
                             : it.check == MI::Check::radio_on ? menu::Check::radio_on
                             : it.check == MI::Check::radio_off ? menu::Check::radio_off : menu::Check::none;
            entries.push_back(menu::Item{.label = it.label, .keys = beginner(m) ? eemacs::core::pretty_keys(it.keys, key_style(m)) : it.keys, .enabled = it.enabled, .check = check,
                                         .submenu = it.kind == MI::Kind::submenu});
        }
        if (m.lisp_menu_title)
            f.floats.push_back({Menu{.id = kLispMenu, .entries = std::move(entries), .selected = m.menu_sel},
                                anchor::Below{target::MenuTitle{*m.lisp_menu_title}}});
        else
            f.floats.push_back({Menu{.id = kLispMenu, .entries = std::move(entries), .selected = m.menu_sel}, anchor::At{m.menu_at}});
    }
    // a hover card, just under the word it explains (over it when the window ends first)
    if (m.hover && !m.minibuffer && !(m.snapshot && m.snapshot->minibuffer) && !m.open_menu && std::holds_alternative<overlay::None>(m.overlay))
        if (auto card = hover_card(m, *m.hover)) {
            Anchor where = anchor::At{m.hover->at};
            bool seen = true;   // the word may have scrolled away under a resting pointer
            const auto it = m.text_rects.find(std::to_underlying(m.hover->window));
            const Window* w = find_window(m.tree, m.hover->window);
            if (it != m.text_rects.end() && w) {
                const mayag::Vec2 o = it->second.position.target();
                const mayag::Vec2 on = TextArea::place(w->vp, m.look, m.hover->word.beg);
                const float wide = m.hover->word.end.line == m.hover->word.beg.line
                                       ? static_cast<float>(std::max(1, m.hover->word.end.col - m.hover->word.beg.col)) * m.look.cell_w : m.look.cell_w;
                where = anchor::Under{mayag::Rect{{m.hover->gutter ? m.hover->at.x + 4 : o.x + on.x, o.y + on.y}, {wide, m.look.line_h}}};
                seen = on.y >= 0.0f && (!it->second.ready() || on.y < it->second.extent.target().y);
            }
            if (seen) f.floats.push_back({std::move(*card), std::move(where)});
        }

    if (m.tab_drag && m.tab_drag->moved && m.pointer) {   // what letting go here would do
        using Where = DropZone::Where;
        const auto drop = tab_drop(m);
        const bool file = !m.tab_drag->path.empty();
        const Window* onto = drop ? find_window(m.tree, drop->to) : nullptr;
        const bool panel = onto && onto->panel;
        if (drop) {
            const mayag::Rect a = DropZone::area(drop->pane, drop->where, m.look.tab_h, drop->mark_x);
            f.floats.push_back({DropZone{.where = drop->where, .size = a.size}, anchor::Exactly{a.origin}});
        }
        const std::string_view says = !drop ? "Drop on a pane, or near its edge for a new one"
                                      : drop->where == Where::left ? "A new pane on the left"
                                      : drop->where == Where::right ? "A new pane on the right"
                                      : drop->where == Where::above ? "A new pane above"
                                      : drop->where == Where::below ? "A new pane below"
                                      : drop->where == Where::strip ? "Move here"
                                      : file && !terminal_of(m, drop->to).empty() ? "Type its path here"
                                      : file ? "Open in this pane" : panel ? "Move to the panel" : "Move to this pane";
        f.floats.push_back({DragGhost{.name = m.tab_drag->name, .hint = std::string(says), .can = drop.has_value()},
                            anchor::At{mayag::Vec2{m.pointer->x + 14, m.pointer->y + 18}}});
    }
    if (m.open_menu) {
        auto spec = menu_spec(m, *m.open_menu);
        Float fl{Menu{.id = *m.open_menu, .entries = std::move(spec.entries), .selected = m.menu_sel},
                 anchor::Below{target::MenuTitle{*m.open_menu}}};
        if (!m.prefs.menu_bar) fl.anchor = anchor::At{mayag::Vec2{8.0f, 8.0f}};   // F10 with the bar hidden: from the corner
        f.floats.push_back(std::move(fl));
    }
    std::visit(overloaded{
        [](const overlay::None&) {},
        [&](const overlay::WhichKey& wk) {
            if (!m.prefs.which_key) return;   // Key hints off: the prefix waits quietly (shown in the echo area)
            const KeyStyle ks = key_style(m);
            WhichKey w{.prefix = pretty_keys(wk.prefix, ks)};
            for (const auto& b : eemacs::core::prefix_map(wk.prefix))
                w.bindings.push_back({pretty_keys(b.key, ks),
                                      std::string(beginner(m) ? b.title : b.description), b.prefix});
            f.floats.push_back({std::move(w), anchor::Docked{}});
        },
        [&](const overlay::Magit&) {
            Transient t{.title = "Commit"};
            for (const auto& g : magit_groups()) {
                Transient::Group tg{.heading = std::string(g.heading)};
                for (const auto& s : g.suffixes)
                    tg.suffixes.push_back({std::string(s.key), std::string(s.description),
                                           s.argument ? std::optional<bool>(m.magit_args[static_cast<std::size_t>(*s.argument)])
                                                      : std::nullopt,
                                           std::string(s.flag)});
                t.groups.push_back(std::move(tg));
            }
            f.floats.push_back({std::move(t), anchor::Docked{}});
        },
        [&](const overlay::Corfu& c) {
            f.floats.push_back({CompletionPopup{.items = corfu_items(), .selected = c.selected, .offset = c.offset, .rows = 8},
                                anchor::AtPoint{c.window}});
        },
        [&](const overlay::Context& c) {
            auto spec = context_spec(m);
            f.floats.push_back({Menu{.id = kContextMenu, .entries = std::move(spec.entries)}, anchor::At{c.at ? c.at : m.menu_at}});
        },
        [&](const overlay::TreeMenu& t) {
            f.floats.push_back({Menu{.id = kTreeMenu, .entries = tree_menu_entries(m, t.row)}, anchor::At{m.menu_at}});
        },
        [&](const overlay::ChangeMenu& c) {
            f.floats.push_back({Menu{.id = kChangeMenu, .entries = change_menu_entries(m, c.window, c.line)}, anchor::At{m.menu_at}});
        },
        [&](const overlay::QuitPrompt& q) {
            f.floats.push_back({quit_chooser(m, q.selected), anchor::Docked{}});
        },
        [&](const overlay::Onboarding& o) {
            f.floats.push_back({setup_chooser(m, o.selected), anchor::Docked{}});
        },
        [&](const overlay::Eldoc& e) {
            f.floats.push_back({Tooltip{.title = "Node TextArea::view(const Ctx& c) const",
                                        .body = {"Build the window body: gutter, text and scroll bar. Only the visible "
                                                 "rows are built, so cost is independent of buffer size."}},
                                anchor::AtPoint{e.window}});
        },
    }, m.overlay);
    if (m.whole)
        if (const Window* w = find_window(m.tree, *m.whole); w && w->media) f.stage = w->media, f.stage_of = w->id;
    if (m.picture_whole)
        if (const Window* w = find_window(m.tree, *m.picture_whole); w && w->picture)
            f.picture_stage = Picture{.window = w->id, .look = {}, .scroll = w->vp.scroll, .doc = w->vp.doc};
    return f;
}

} // namespace eemacs::app
