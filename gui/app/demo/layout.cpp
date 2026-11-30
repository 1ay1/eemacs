// demo — window layouts ⇄ core's frontend-neutral LayoutNode, so each
// workspace tab's panes can be saved in custom.el and rebuilt next launch.

#include "demo/reduce.hpp"

#include <eemacs/core/layout.hpp>

#include <utility>

namespace demo {

namespace {

using eemacs::core::LayoutNode;

[[nodiscard]] LayoutNode to_node(const WindowNode& n, WindowId selected) {
    if (const auto* w = std::get_if<Window>(&n.node)) return LayoutNode::window(w->buffer.name, w->id == selected);
    const auto& s = std::get<Split>(n.node);
    LayoutNode out{s.axis == Axis::row ? LayoutNode::Kind::row : LayoutNode::Kind::column, {}, false, s.weights, {}};
    for (const auto& c : s.children) out.children.push_back(to_node(c, selected));
    out.weights.resize(out.children.size(), 1.0f);
    return out;
}

/// A window like `like` (its display options, tab line, header line) showing `name`.
[[nodiscard]] Window window_for(Model& m, const Window& like, const std::string& name) {
    Window w = like;
    w.id = WindowId{m.next_window++};
    w.selected = false;
    const Buffer* b = buffer_named(m, name);
    if (!b) b = buffer_named(m, "Welcome");   // a buffer this preview doesn't have any more
    if (b) show(w, *b);   // show() gives it its own ScrollState
    if (is_page(w.buffer.name)) {            // pages: no line numbers, fill column or guides
        w.display.numbers = LineNumbers::off;
        w.display.fill_column.reset();
        w.display.indent_guides = false;
    }
    return w;
}

[[nodiscard]] WindowNode from_node(Model& m, const LayoutNode& n, const Window& like, WindowId& selected) {
    if (n.kind == LayoutNode::Kind::window) {
        Window w = window_for(m, like, n.buffer);
        if (n.selected) selected = w.id;
        return WindowNode{std::move(w)};
    }
    Split s{.id = SplitId{m.next_split++}, .axis = n.kind == LayoutNode::Kind::row ? Axis::row : Axis::column,
            .weights = n.weights};
    for (const auto& c : n.children) s.children.push_back(from_node(m, c, like, selected));
    return WindowNode{std::move(s)};
}

/// The window new windows copy their look from: the first code window on screen.
[[nodiscard]] Window template_window(const Model& m) {
    std::optional<Window> code, any;
    for_each_window(m.tree, [&](const Window& w) {
        if (!any) any = w;
        if (!code && !is_page(w.buffer.name)) code = w;
    });
    Window t = code ? *code : any ? *any : Window{};
    t.display = code ? code->display : Display{};
    return t;
}

} // namespace

std::vector<std::optional<LayoutNode>> tab_layouts_for_save(const Model& m) {
    std::vector<std::optional<LayoutNode>> out;
    for (const int id : m.tabs.ids) {
        if (id == m.tabs.current_id()) out.emplace_back(to_node(m.tree, m.selected));
        else if (const auto it = m.tab_layouts.find(id); it != m.tab_layouts.end())
            out.emplace_back(to_node(it->second.tree, it->second.selected));
        else out.emplace_back(std::nullopt);   // never shown this session: nothing to keep
    }
    return out;
}

void restore_tab_layouts(Model& m, std::span<const std::optional<LayoutNode>> saved) {
    const Window like = template_window(m);
    for (std::size_t i = 0; i < saved.size() && i < m.tabs.ids.size(); ++i) {
        if (!saved[i] || saved[i]->windows() == 0) continue;
        // the current tab already shows this layout (the usual case): keep its windows as they are
        if (m.tabs.ids[i] == m.tabs.current_id() && to_node(m.tree, m.selected) == *saved[i]) continue;
        WindowId sel{};
        WindowNode t = from_node(m, *saved[i], like, sel);
        if (sel == WindowId{}) for_each_window(std::as_const(t), [&](const Window& w) { if (sel == WindowId{}) sel = w.id; });
        if (m.tabs.ids[i] == m.tabs.current_id()) {
            m.tree = std::move(t);
            m.selected = sel;
            for_each_window(m.tree, [&](Window& w) { w.selected = w.id == sel; });
        } else {
            m.tab_layouts[m.tabs.ids[i]] = {std::move(t), sel};
        }
    }
}

} // namespace demo
