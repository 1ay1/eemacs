// eemacs::app — view: the Model projected into the widget tree.

#include "editor/reduce.hpp"

#include <eemacs/core/palette.hpp>

#include "editor/backend.hpp"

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
        .status = std::string(f.theme->name),
        .search_keys = keys_for(m, Command::execute_command),
        .search_hint = beginner(m) ? "Search commands…" : "Search commands",
    };
    // Workspaces are an Emacs power tool: beginners see the bar once they
    // have a second one.
    if (show_tab_bar(m)) f.tab_bar = TabBar{.tabs = m.tabs.names, .current = m.tabs.current};
    if (m.sidebar) f.sidebar = sidebar_of(m);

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
        if (w.app_buffer) {
            w.display.numbers = LineNumbers::off;
            w.display.fill_column.reset();
            w.display.indent_guides = false;
        }
        if (w.lisp_numbers) w.display.numbers = *w.lisp_numbers;
        if (w.no_trailing) w.display.trailing_whitespace = false;
        w.number = n++;
        w.recording = m.macro && w.selected ? std::optional<std::string>("Def") : std::nullopt;
        if (w.buffer.name == "Welcome") w.page = welcome_page(m);
        else if (w.buffer.name == "Settings") w.page = settings_page(m);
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
            if (w.selected)
                status = FrameStatus{.window = w.id, .buffer = w.buffer, .point = w.vp.point, .page = w.page.has_value()};
        }
    });
    f.echo = EchoArea{.state = on_engine(m) ? engine_echo(m) : echo_state(m), .keys = pretty_keys(m.keys, key_style(m)), .status = std::move(status)};
    if (m.minibuffer && beginner(m))
        f.floats.push_back({palette_of(m), anchor::Docked{}});
    if (auto p = engine_palette(m)) f.floats.push_back({std::move(*p), anchor::Docked{}});
    if (auto pop = engine_popup(m)) f.floats.push_back({std::move(*pop), anchor::AtPoint{m.selected}});
    // signature help: above the cursor (a completion popup goes below)
    if (m.snapshot && m.snapshot->signature && !m.minibuffer && std::holds_alternative<overlay::None>(m.overlay) &&
        m.snapshot->signature->window == std::to_underlying(m.selected) && !m.snapshot->signature->text.empty()) {
        const auto& sg = *m.snapshot->signature;
        f.floats.push_back({Tooltip{.max_width = 640, .signature = sg.text, .active_beg = sg.active_beg, .active_end = sg.active_end},
                            anchor::AbovePoint{m.selected}});
    }
    if (auto fb = engine_find_bar(m)) f.floats.push_back({std::move(*fb), anchor::OverWindow{m.selected}});
    // a menu Lisp built (context-menu-mode): drawn natively, items from Lisp
    if (m.snapshot && m.snapshot->lisp_menu) {
        std::vector<menu::Entry> entries;
        for (const auto& it : *m.snapshot->lisp_menu) {
            using MI = eemacs::core::Snapshot::MenuItemView;
            if (it.kind == MI::Kind::separator) { entries.push_back(menu::Separator{}); continue; }
            const auto check = it.check == MI::Check::on ? menu::Check::on : it.check == MI::Check::off ? menu::Check::off
                             : it.check == MI::Check::radio_on ? menu::Check::radio_on
                             : it.check == MI::Check::radio_off ? menu::Check::radio_off : menu::Check::none;
            entries.push_back(menu::Item{.label = it.label, .keys = it.keys, .enabled = it.enabled, .check = check,
                                         .submenu = it.kind == MI::Kind::submenu});
        }
        if (m.lisp_menu_title)
            f.floats.push_back({Menu{.id = kLispMenu, .entries = std::move(entries), .selected = m.menu_sel},
                                anchor::Below{target::MenuTitle{*m.lisp_menu_title}}});
        else
            f.floats.push_back({Menu{.id = kLispMenu, .entries = std::move(entries), .selected = m.menu_sel}, anchor::At{}});
    }
    // a hover card, just under the word it explains
    if (m.hover && !m.minibuffer && !m.open_menu && std::holds_alternative<overlay::None>(m.overlay))
        if (auto card = hover_card(m, *m.hover)) {
            mayag::Vec2 at = m.hover->at;
            const auto it = m.text_rects.find(std::to_underlying(m.hover->window));
            const Window* w = find_window(m.tree, m.hover->window);
            if (it != m.text_rects.end() && w) {
                const mayag::Vec2 o = it->second.position.target();
                const float x = m.hover->gutter ? m.hover->at.x + 4
                                                : o.x + TextArea::text_x(w->vp, m.look) + static_cast<float>(m.hover->word.beg.col) * m.look.cell_w;
                at = {x, o.y + w->vp.pos.y_of(m.hover->word.beg.line + 1, m.look.line_h) + 2};
            }
            f.floats.push_back({std::move(*card), anchor::At{at}});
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
            f.floats.push_back({Menu{.id = kContextMenu, .entries = std::move(spec.entries)}, anchor::At{c.at}});
        },
        [&](const overlay::TreeMenu& t) {
            f.floats.push_back({Menu{.id = kTreeMenu, .entries = tree_menu_entries(m, t.row)}, anchor::At{}});
        },
        [&](const overlay::ChangeMenu& c) {
            f.floats.push_back({Menu{.id = kChangeMenu, .entries = change_menu_entries(m, c.window, c.line)}, anchor::At{}});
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
    return f;
}

} // namespace eemacs::app
