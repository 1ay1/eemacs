// demo — window layouts ⇄ core's frontend-neutral LayoutNode, so each
// workspace tab's panes can be saved in custom.el and rebuilt next launch.

#include "demo/reduce.hpp"

#include <eemacs/core/layout.hpp>

#include <algorithm>
#include <utility>

namespace demo {

namespace {

using eemacs::core::LayoutNode;

[[nodiscard]] LayoutNode to_node(const WindowNode& n, WindowId selected, float line_h) {
    if (const auto* w = std::get_if<Window>(&n.node)) {
        LayoutNode out = LayoutNode::window(w->buffer.name, w->id == selected);
        out.line = w->vp.point.line;   // where the cursor is and what's scrolled into view
        out.col = w->vp.point.col;
        out.tabs = std::vector<std::string>{};   // the pane's tab line: its files, or none
        if (w->tabs)
            for (const auto& t : *w->tabs) out.tabs->push_back(t.name);
        out.top = static_cast<int>(w->vp.scroll->offset.y / std::max(1.0f, line_h) + 0.5f);
        return out;
    }
    const auto& s = std::get<Split>(n.node);
    LayoutNode out{s.axis == Axis::row ? LayoutNode::Kind::row : LayoutNode::Kind::column, {}, false, s.weights, {}, 0, 0, 0, std::nullopt};
    for (const auto& c : s.children) out.children.push_back(to_node(c, selected, line_h));
    out.weights.resize(out.children.size(), 1.0f);
    return out;
}

/// Put a pane's saved tab line back (files this preview no longer has are left out).
void apply_tabs(const Model& m, Window& w, const std::optional<std::vector<std::string>>& names) {
    if (!names) return;   // not recorded: keep what the pane has
    std::vector<TabLine::Tab> tabs;
    for (const auto& name : *names)
        if (const Buffer* tb = buffer_named(m, name)) tabs.push_back({name, tb->info.modified});
    if (tabs.empty()) { w.tabs.reset(); return; }
    w.current_tab = 0;
    for (std::size_t i = 0; i < tabs.size(); ++i)
        if (tabs[i].name == w.buffer.name) w.current_tab = static_cast<int>(i);
    w.tabs = std::move(tabs);
}

/// A window like `like` (its display options, tab line, header line) showing `name`.
[[nodiscard]] Window window_for(Model& m, const Window& like, const LayoutNode& n) {
    const std::string& name = n.buffer;
    Window w = like;
    w.id = WindowId{m.next_window++};
    w.selected = false;
    const Buffer* b = buffer_named(m, name);
    if (!b) b = buffer_named(m, "Welcome");   // a buffer this preview doesn't have any more
    apply_tabs(m, w, n.tabs);   // the pane's own tab line, as it was
    if (b) show(w, *b);   // show() gives it its own ScrollState
    if (b && b->info.name == name && !is_page(name)) {   // the cursor and the view, as they were
        const Text& t = *w.vp.text;
        w.vp.point.line = std::clamp(n.line, 0, std::max(0, t.line_count() - 1));
        w.vp.point.col = std::clamp(n.col, 0, col_count(t.line(w.vp.point.line)));
        const int top = std::clamp(n.top, 0, std::max(0, t.line_count() - 1));
        // offset, not scroll_to: a fresh ScrollState hasn't been measured (scroll_to would clamp to 0);
        // layout clamps the offset into range once it has
        w.vp.scroll->offset = {0, static_cast<float>(top) * std::max(1.0f, m.look.line_h)};
    }
    if (is_page(w.buffer.name)) {            // pages: no line numbers, fill column or guides
        w.display.numbers = LineNumbers::off;
        w.display.fill_column.reset();
        w.display.indent_guides = false;
    }
    return w;
}

[[nodiscard]] WindowNode from_node(Model& m, const LayoutNode& n, const Window& like, WindowId& selected) {
    if (n.kind == LayoutNode::Kind::window) {
        Window w = window_for(m, like, n);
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

/// When `n` has the shape of the windows already in `node` (same splits, same
/// buffers), keep those windows and only put the cursor, the view and the
/// selection back; false (nothing changed) when the shape differs.
[[nodiscard]] bool apply_positions(const Model& m, WindowNode& node, const LayoutNode& n, WindowId& selected, float line_h) {
    if (auto* w = std::get_if<Window>(&node.node)) {
        if (n.kind != LayoutNode::Kind::window || n.buffer != w->buffer.name) return false;
        if (n.selected) selected = w->id;
        apply_tabs(m, *w, n.tabs);
        if (is_page(w->buffer.name)) return true;
        const Text& t = *w->vp.text;
        w->vp.point.line = std::clamp(n.line, 0, std::max(0, t.line_count() - 1));
        w->vp.point.col = std::clamp(n.col, 0, col_count(t.line(w->vp.point.line)));
        w->vp.scroll->offset = {0, static_cast<float>(std::clamp(n.top, 0, std::max(0, t.line_count() - 1))) *
                                         std::max(1.0f, line_h)};
        return true;
    }
    auto& sp = std::get<Split>(node.node);
    const auto kind = sp.axis == Axis::row ? LayoutNode::Kind::row : LayoutNode::Kind::column;
    if (n.kind != kind || n.children.size() != sp.children.size()) return false;
    for (std::size_t i = 0; i < n.children.size(); ++i)
        if (!apply_positions(m, sp.children[i], n.children[i], selected, line_h)) return false;
    sp.weights = n.weights;
    return true;
}

} // namespace

std::vector<std::optional<LayoutNode>> tab_layouts_for_save(const Model& m) {
    std::vector<std::optional<LayoutNode>> out;
    for (const int id : m.tabs.ids) {
        if (id == m.tabs.current_id()) out.emplace_back(to_node(m.tree, m.selected, m.look.line_h));
        else if (const auto it = m.tab_layouts.find(id); it != m.tab_layouts.end())
            out.emplace_back(to_node(it->second.tree, it->second.selected, m.look.line_h));
        else out.emplace_back(std::nullopt);   // never shown this session: nothing to keep
    }
    return out;
}

void restore_tab_layouts(Model& m, std::span<const std::optional<LayoutNode>> saved) {
    const Window like = template_window(m);
    for (std::size_t i = 0; i < saved.size() && i < m.tabs.ids.size(); ++i) {
        if (!saved[i] || saved[i]->windows() == 0) continue;
        // the current tab already shows this layout (the usual case): keep its windows as they are
        // the current tab already shows this shape (the usual case): keep its windows, put the
        // cursor, the view and the selection back (a check on a copy first: all or nothing)
        if (m.tabs.ids[i] == m.tabs.current_id()) {
            WindowNode probe = m.tree;
            WindowId keep = m.selected;
            if (apply_positions(m, probe, *saved[i], keep, m.look.line_h)) {
                m.tree = std::move(probe);
                m.selected = keep;
                for_each_window(m.tree, [&](Window& w) { w.selected = w.id == keep; });
                continue;
            }
        }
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
