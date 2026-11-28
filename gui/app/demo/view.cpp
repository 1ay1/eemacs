// demo — view: the Model projected into the widget tree.

#include "demo/commands.hpp"

namespace demo {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

[[nodiscard]] std::string_view prompt_for(Reading r) noexcept {
    switch (r) {
        case Reading::command: return "M-x";
        case Reading::buffer:  return "Switch to buffer";
        case Reading::theme:   return "Load theme";
    }
    return ">";
}

[[nodiscard]] EchoState echo_state(const Model& m) {
    if (!m.minibuffer) return m.echo;
    const auto& mb = *m.minibuffer;
    auto cands = candidates(m);
    const int n = static_cast<int>(cands.size());
    return echo::Prompt{
        .minibuffer = Minibuffer{
            .prompt = std::string(prompt_for(mb.reading)),
            .input = mb.input,
            .cursor = mb.cursor,
            .default_value = mb.reading == Reading::buffer ? std::optional<std::string>("*scratch*") : std::nullopt,
            .count = std::to_string(n ? mb.selected + 1 : 0) + "/" + std::to_string(n),
        },
        .completions = Completions{.candidates = std::move(cands), .selected = mb.selected, .offset = mb.offset, .rows = 10},
    };
}

} // namespace

Frame frame(const Model& m) {
    Frame f;
    f.theme = &current_theme(m);
    f.menu_bar = MenuBar{
        .titles = {kMenuTitles.begin(), kMenuTitles.end()},
        .open = m.open_menu,
        .status = std::string(f.theme->name),
    };
    f.tab_bar = TabBar{.tabs = m.frame_tabs, .current = m.frame_tab};

    f.windows.root = m.tree;
    int n = 1;
    for_each_window(f.windows.root, [&](Window& w) {
        w.selected = w.id == m.selected;
        w.number = n++;
        w.recording = m.macro && w.selected ? std::optional<std::string>("Def") : std::nullopt;
    });
    f.echo = EchoArea{.state = echo_state(m), .keys = m.keys};

    if (m.open_menu) {
        auto spec = menu_spec(m, *m.open_menu);
        f.floats.push_back({Menu{.id = *m.open_menu, .entries = std::move(spec.entries), .selected = m.menu_sel},
                            anchor::Below{target::MenuTitle{*m.open_menu}}});
    }
    std::visit(overloaded{
        [](const overlay::None&) {},
        [&](const overlay::WhichKey& wk) {
            WhichKey w{.prefix = wk.prefix};
            for (const auto& b : c_x_map())
                w.bindings.push_back({std::string(b.key), std::string(b.description), b.prefix});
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
        [&](const overlay::Eldoc& e) {
            f.floats.push_back({Tooltip{.title = "Node TextArea::view(const Ctx& c) const",
                                        .body = {"Build the window body: gutter, text and scroll bar. Only the visible "
                                                 "rows are built, so cost is independent of buffer size."}},
                                anchor::AtPoint{e.window}});
        },
    }, m.overlay);
    return f;
}

} // namespace demo
