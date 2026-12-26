#include <eemacs/tui/widgets/frame/window_tree/window_tree.hpp>

#include <algorithm>
#include <numeric>

#include <maya/dsl.hpp>

#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

namespace {

[[nodiscard]] float weight(const Split& s, std::size_t i) noexcept {
    return i < s.weights.size() && s.weights[i] > 0.f ? s.weights[i] : 1.f;
}

Element view_node(const WindowNode& n, const Interaction& ix);

Element view_split(const Split& s, const Interaction& ix) {
    std::vector<Element> kids;
    for (std::size_t i = 0; i < s.children.size(); ++i) {
        if (i > 0 && s.axis == Axis::row)
            kids.push_back(Divider{.split = s.id, .index = static_cast<std::uint8_t>(i - 1), .ix = ix});
        // flex-basis 0 + grow = weight ⇒ exact proportions, independent of content.
        kids.push_back(maya::detail::box()
                           .direction(s.axis == Axis::row ? maya::FlexDirection::Column
                                                          : maya::FlexDirection::Row)
                           .grow(weight(s, i))
                           .shrink(1.f)
                           .basis(maya::Dimension::fixed(0))
                           .min_width(maya::Dimension::fixed(1))
                           .min_height(maya::Dimension::fixed(1))(view_node(s.children[i], ix)));
    }
    auto b = maya::detail::box()
                 .direction(s.axis == Axis::row ? maya::FlexDirection::Row : maya::FlexDirection::Column)
                 .grow(1.f);
    Element e = b(std::move(kids));
    if (auto* bx = maya::as_box(e)) bx->hit_id = encode(target::Split{s.id});
    return e;
}

Element view_node(const WindowNode& n, const Interaction& ix) {
    if (const auto* w = std::get_if<Window>(&n.node)) {
        Window copy = *w;
        copy.ix = ix;
        return copy.view();
    }
    return view_split(std::get<Split>(n.node), ix);
}

template <class Node, class F>
void walk(Node& n, F&& f) {
    if (auto* w = std::get_if<Window>(&n.node)) { f(*w); return; }
    for (auto& c : std::get<Split>(n.node).children) walk(c, f);
}

template <class Node>
auto* find_w(Node& n, WindowId id) noexcept {
    using W = std::conditional_t<std::is_const_v<Node>, const Window, Window>;
    W* out = nullptr;
    walk(n, [&](W& w) { if (!out && w.id == id) out = &w; });
    return out;
}

[[nodiscard]] bool contains(const WindowNode& n, WindowId id) noexcept {
    return find_window(n, id) != nullptr;
}

/// Last window of a subtree in visual order along a column (bottom-most).
[[nodiscard]] bool is_bottom_of(const WindowNode& n, WindowId id) noexcept {
    if (const auto* w = std::get_if<Window>(&n.node)) return w->id == id;
    const auto& s = std::get<Split>(n.node);
    if (s.axis == Axis::column) return !s.children.empty() && is_bottom_of(s.children.back(), id);
    return std::ranges::any_of(s.children, [&](const WindowNode& c) { return is_bottom_of(c, id); });
}

} // namespace

Element WindowTree::view() const {
    using namespace maya::dsl;
    return (box()(view_node(root, ix)) | grow(1)).build();
}

void for_each_window(const WindowNode& n, const std::function<void(const Window&)>& f) { walk(n, f); }
void for_each_window(WindowNode& n, const std::function<void(Window&)>& f) { walk(n, f); }

Window*       find_window(WindowNode& n, WindowId id) noexcept { return find_w(n, id); }
const Window* find_window(const WindowNode& n, WindowId id) noexcept { return find_w(n, id); }

Split* find_split(WindowNode& n, SplitId id) noexcept {
    auto* s = std::get_if<Split>(&n.node);
    if (!s) return nullptr;
    if (s->id == id) return s;
    for (auto& c : s->children)
        if (auto* r = find_split(c, id)) return r;
    return nullptr;
}

std::optional<Seam> seam_below(const WindowNode& n, WindowId id) noexcept {
    const auto* s = std::get_if<Split>(&n.node);
    if (!s) return std::nullopt;
    for (std::size_t i = 0; i < s->children.size(); ++i) {
        if (!contains(s->children[i], id)) continue;
        // deeper seams win (the innermost split that has a sibling below)
        if (auto deeper = seam_below(s->children[i], id)) return deeper;
        if (s->axis == Axis::column && i + 1 < s->children.size() &&
            is_bottom_of(s->children[i], id))
            return Seam{s->id, static_cast<int>(i)};
        return std::nullopt;
    }
    return std::nullopt;
}

void nudge(Split& s, int i, int cells, int extent, int min_cells) noexcept {
    const std::size_t n = s.children.size();
    if (i < 0 || static_cast<std::size_t>(i) + 1 >= n || extent <= 0) return;
    s.weights.resize(n, 1.f);
    for (auto& w : s.weights) if (w <= 0.f) w = 1.f;
    const float total = std::accumulate(s.weights.begin(), s.weights.end(), 0.f);
    const float per_cell = total / static_cast<float>(extent);
    const auto a = static_cast<std::size_t>(i), b = a + 1;
    const float pair = s.weights[a] + s.weights[b];
    const float floor_w = per_cell * static_cast<float>(min_cells);
    if (pair <= 2 * floor_w) return;
    const float na = std::clamp(s.weights[a] + per_cell * static_cast<float>(cells), floor_w, pair - floor_w);
    s.weights[a] = na;
    s.weights[b] = pair - na;
}

bool split_window(WindowNode& root, WindowId id, Axis axis, Window fresh, SplitId sid) {
    if (auto* w = std::get_if<Window>(&root.node)) {
        if (w->id != id) return false;
        Split s{.id = sid, .axis = axis};
        s.children.push_back(WindowNode{std::move(*w)});
        s.children.push_back(WindowNode{std::move(fresh)});
        s.weights = {1.f, 1.f};
        root.node = std::move(s);
        return true;
    }
    auto& s = std::get<Split>(root.node);
    for (std::size_t i = 0; i < s.children.size(); ++i) {
        auto* leaf = std::get_if<Window>(&s.children[i].node);
        if (leaf && leaf->id == id && s.axis == axis) {
            // same-axis split: insert a sibling, halving this child's weight
            s.weights.resize(s.children.size(), 1.f);
            const float half = s.weights[i] / 2;
            s.weights[i] = half;
            s.children.insert(s.children.begin() + static_cast<long>(i) + 1, WindowNode{std::move(fresh)});
            s.weights.insert(s.weights.begin() + static_cast<long>(i) + 1, half);
            return true;
        }
        if (split_window(s.children[i], id, axis, fresh, sid)) return true;
    }
    return false;
}

bool delete_window(WindowNode& root, WindowId id) {
    auto* s = std::get_if<Split>(&root.node);
    if (!s) return false;
    for (std::size_t i = 0; i < s->children.size(); ++i) {
        auto* leaf = std::get_if<Window>(&s->children[i].node);
        if (leaf && leaf->id == id) {
            s->children.erase(s->children.begin() + static_cast<long>(i));
            if (i < s->weights.size()) s->weights.erase(s->weights.begin() + static_cast<long>(i));
            if (s->children.size() == 1) {
                WindowNode only = std::move(s->children.front());
                root = std::move(only);
            }
            return true;
        }
        if (delete_window(s->children[i], id)) return true;
    }
    return false;
}

} // namespace eemacs::tui
