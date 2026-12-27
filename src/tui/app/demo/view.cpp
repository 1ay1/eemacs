// demo — view: the Model projected into the widget tree.

#include "demo/reduce.hpp"

#include <eemacs/core/palette.hpp>

namespace demo {

namespace {

[[nodiscard]] std::string_view prompt_for(const Model& m, Reading r) noexcept {
    const bool easy = beginner(m);
    switch (r) {
        case Reading::command: return easy ? "Run: " : "M-x ";
        case Reading::buffer:  return easy ? "Go to file: " : "Switch to buffer: ";
        case Reading::theme:   return easy ? "Theme: " : "Load custom theme: ";
        case Reading::file:    return easy ? "Open file: " : "Find file in project: ";
        case Reading::problem: return easy ? "Problems: " : "Flymake diagnostics: ";
    }
    return "> ";
}

[[nodiscard]] EchoState echo_state(const Model& m) {
    // beginners read in the floating palette; Emacs Mode in the minibuffer
    if (!m.minibuffer || beginner(m)) return m.echo;
    const auto& mb = *m.minibuffer;
    auto cands = candidates(m);
    const int n = static_cast<int>(cands.size());
    const std::string count = std::to_string(n ? mb.selected + 1 : 0) + "/" + std::to_string(n);
    return echo::Prompt{
        .minibuffer = Minibuffer{
            .prompt = std::string(prompt_for(m, mb.reading)),
            .input = mb.input,
            .cursor = mb.cursor,
            .default_value = mb.reading == Reading::buffer && !beginner(m) ? std::optional<std::string>("*scratch*")
                                                                          : std::nullopt,
            .count = count,
        },
        .completions = Completions{
            .candidates = std::move(cands),
            .selected = mb.selected,
            .offset = mb.offset,
            .rows = 9,
        },
    };
}

template <class... F> struct overloaded : F... { using F::operator()...; };

} // namespace

Palette palette_of(const Model& m) {
    const auto& mb = *m.minibuffer;
    const auto f = static_cast<eemacs::core::PaletteFor>(mb.reading);
    const auto txt = eemacs::core::palette_text(f);
    auto cands = candidates(m);
    const int n = static_cast<int>(cands.size());
    return Palette{
        .input = mb.input,
        .cursor = mb.cursor,
        .placeholder = std::string(txt.placeholder),
        .count = eemacs::core::result_count(n),
        .hint = std::string(txt.hint),
        .keys_hint = eemacs::core::palette_keys(f),
        .list = Completions{.candidates = std::move(cands), .selected = mb.selected, .offset = mb.offset, .rows = 9},
    };
}

int minibuffer_input_offset(const Model& m) {
    if (m.minibuffer && beginner(m)) return Palette::field_offset();
    const auto st = echo_state(m);
    if (const auto* p = std::get_if<echo::Prompt>(&st)) return p->minibuffer.input_offset();
    return 0;
}

Frame frame(const Model& m) {
    Frame f;
    const auto titles = menu_titles(m);
    if (m.prefs.menu_bar)
    f.menu_bar = MenuBar{
        .titles = {titles.begin(), titles.end()},
        .open = m.open_menu,
        .status = std::string(themes::all()[m.theme].name),
    };
    // Workspaces are a power tool: beginners see the bar once they have a second one.
    if (show_tab_bar(m)) f.tab_bar = TabBar{.tabs = m.tabs.names, .current = m.tabs.current};
    if (m.sidebar) { f.sidebar = sidebar_of(m); f.sidebar->width = sidebar_width_of(m); }

    f.windows.root = m.tree.root;
    int n = 1;
    std::optional<FrameStatus> status;
    for_each_window(f.windows.root, [&](Window& w) {
        w.selected = w.id == m.selected;
        w.keys = !m.minibuffer && !(m.tree_filter && m.tree_filter->typing);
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
        // one status bar for the frame instead of a mode line per window
        if (frame_status_bar(m)) {
            w.mode_line = false;
            if (w.selected) status = FrameStatus{.window = w.id, .buffer = w.buffer, .point = w.vp.point};
        }
    });

    // pending prefix: "C-x-" in Emacs notation, "Ctrl+X" for beginners
    std::string keys = m.keys;
    if (beginner(m) && !keys.empty()) {
        if (keys.ends_with('-')) keys.pop_back();   // "C-x p-" → "C-x p" → "Ctrl+X, p"
        keys = pretty_keys(keys, key_style(m));
    }
    f.echo = EchoArea{.state = echo_state(m), .keys = std::move(keys), .status = std::move(status)};

    if (m.open_menu) {
        auto spec = menu_spec(m, *m.open_menu);
        Anchor at = anchor::Below{target::MenuTitle{*m.open_menu}};
        if (!m.prefs.menu_bar) at = anchor::AtCell{Cell{1, 0}};   // F10 with the bar hidden: from the corner
        f.layers.push_back({Menu{.id = *m.open_menu, .entries = std::move(spec.entries), .selected = m.menu_sel},
                            std::move(at)});
    }
    std::visit(overloaded{
        [](const overlay::None&) {},
        [&](const overlay::WhichKey& wk) {
            if (!m.prefs.which_key) return;   // Key hints off: the prefix shows in the echo area only
            const KeyStyle ks = key_style(m);
            WhichKey w{.prefix = pretty_keys(wk.prefix, ks)};
            for (const auto& b : eemacs::core::prefix_map(wk.prefix))
                w.bindings.push_back({pretty_keys(b.key, ks), std::string(beginner(m) ? b.title : b.description),
                                      b.prefix});
            f.layers.push_back({std::move(w), anchor::BottomEdge{}});
        },
        [&](const overlay::Magit&) {
            Transient t{.title = "Commit"};
            for (const auto& g : magit_groups()) {
                Transient::Group tg{.heading = std::string(g.heading)};
                for (const auto& s : g.suffixes)
                    tg.suffixes.push_back({std::string(s.key), std::string(s.description),
                                           s.argument ? std::optional<bool>(m.magit_args[static_cast<std::size_t>(*s.argument)])
                                                      : std::nullopt});
                t.groups.push_back(std::move(tg));
            }
            f.layers.push_back({std::move(t), anchor::BottomEdge{}});
        },
        [&](const overlay::Corfu& c) {
            f.layers.push_back({CompletionPopup{.items = corfu_items(), .selected = c.selected, .offset = c.offset, .rows = 7},
                                anchor::AtPoint{c.window}});
        },
        [&](const overlay::Context& c) {
            auto spec = context_spec(m);
            f.layers.push_back({Menu{.id = kContextMenu, .entries = std::move(spec.entries),
                                     .selected = c.selected >= 0 ? std::optional<int>(c.selected) : std::nullopt},
                                anchor::AtCell{c.at, anchor::Side::over}});
        },
        [&](const overlay::TreeMenu& t) {
            f.layers.push_back({Menu{.id = kTreeMenu, .entries = tree_menu_entries(m, t.row),
                                     .selected = t.selected >= 0 ? std::optional<int>(t.selected) : std::nullopt},
                                anchor::AtCell{t.at, anchor::Side::over}});
        },
        [&](const overlay::ChangeMenu& c) {
            f.layers.push_back({Menu{.id = kChangeMenu, .entries = change_menu_entries(m, c.window, c.line),
                                     .selected = c.selected >= 0 ? std::optional<int>(c.selected) : std::nullopt},
                                anchor::AtCell{c.at, anchor::Side::over}});
        },
        [&](const overlay::Help& h) {
            f.layers.push_back({Tooltip{.title = h.title, .body = h.body},
                                anchor::AtCell{h.at, anchor::Side::above}});
        },
        [&](const overlay::QuitPrompt& q) {
            f.layers.push_back({quit_chooser(m, q.selected), anchor::Centered{}});
        },
        [&](const overlay::Onboarding& o) {
            f.layers.push_back({setup_chooser(o.selected), anchor::Centered{}});
        },
    }, m.overlay);

    // a hover card hangs below the word (above it near the bottom), over everything but menus
    if (m.hover && std::holds_alternative<overlay::None>(m.overlay) && !m.open_menu)
        if (auto card = hover_card(m, *m.hover))
            f.layers.push_back({std::move(*card), anchor::AtCell{m.hover->at, anchor::Side::below}});

    // the palette floats near the top, over everything below it (row 2: under the menu bar)
    if (m.minibuffer && beginner(m)) f.layers.push_back({palette_of(m), anchor::TopCentre{2}});

    if (const auto& hv = m.pointer.hovered()) f.ix.hover = hv->target;
    if (m.pointer.dragging()) f.ix.held = m.pointer.captured();
    return f;
}

} // namespace demo
