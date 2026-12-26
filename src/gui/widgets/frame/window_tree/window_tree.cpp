#include <eemacs/gui/widgets/frame/window_tree/window_tree.hpp>

#include <algorithm>
#include <numeric>

#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {

[[nodiscard]] float weight(const Split& s, std::size_t i) noexcept {
    return i < s.weights.size() && s.weights[i] > 0.f ? s.weights[i] : 1.f;
}

Node view_node(const WindowNode& n, const Ctx& c, const Look& l);

Node view_split(const Split& s, const Ctx& c, const Look& l) {
    using namespace mayag::dsl;
    using mayag::pct;
    std::vector<Node> kids;
    for (std::size_t i = 0; i < s.children.size(); ++i) {
        // side by side: always; stacked: where no mode line is there to drag (a beginner's frame)
        if (i > 0 && (s.axis == Axis::row || l.plain))
            kids.push_back(Divider{.split = s.id, .index = static_cast<std::uint8_t>(i - 1), .stacked = s.axis != Axis::row}.view(c));
        // A zero basis + grow(weight) gives exact proportions, independent of content.
        Node child = view_node(s.children[i], c, l);
        kids.push_back(s.axis == Axis::row
            ? (h(node(std::move(child))) | width(pct(0)) | grow(weight(s, i)) | min_size(0, 0)).build()
            : (v(node(std::move(child))) | height(pct(0)) | grow(weight(s, i)) | min_size(0, 0)).build());
    }
    const std::uint64_t id = encode(target::Split{s.id});
    if (s.extent) c.track(*s.extent, id);
    auto stack = s.axis == Axis::row ? h_list(std::move(kids)) : v_list(std::move(kids));
    return (std::move(stack) | grow() | min_size(0, 0) | on(target::Split{s.id})).build();
}

Node view_node(const WindowNode& n, const Ctx& c, const Look& l) {
    if (const auto* w = std::get_if<Window>(&n.node)) return w->view(c, l);
    return view_split(std::get<Split>(n.node), c, l);
}

template <class Node_, class F>
void walk(Node_& n, F&& f) {
    if (auto* w = std::get_if<Window>(&n.node)) { f(*w); return; }
    for (auto& ch : std::get<Split>(n.node).children) walk(ch, f);
}

template <class Node_>
auto* find_w(Node_& n, WindowId id) noexcept {
    using W = std::conditional_t<std::is_const_v<Node_>, const Window, Window>;
    W* out = nullptr;
    walk(n, [&](W& w) { if (!out && w.id == id) out = &w; });
    return out;
}

[[nodiscard]] bool is_bottom_of(const WindowNode& n, WindowId id) noexcept {
    if (const auto* w = std::get_if<Window>(&n.node)) return w->id == id;
    const auto& s = std::get<Split>(n.node);
    if (s.axis == Axis::column) return !s.children.empty() && is_bottom_of(s.children.back(), id);
    return std::ranges::any_of(s.children, [&](const WindowNode& ch) { return is_bottom_of(ch, id); });
}

} // namespace

Node WindowTree::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    return (h(node(view_node(root, c, look))) | grow() | width(pct(100)) | min_size(0, 0) | on(target::FrameRoot{})).build();
}

void for_each_window(const WindowNode& n, const std::function<void(const Window&)>& f) { walk(n, f); }
void for_each_window(WindowNode& n, const std::function<void(Window&)>& f) { walk(n, f); }
Window*       find_window(WindowNode& n, WindowId id) noexcept { return find_w(n, id); }
const Window* find_window(const WindowNode& n, WindowId id) noexcept { return find_w(n, id); }

Split* find_split(WindowNode& n, SplitId id) noexcept {
    auto* s = std::get_if<Split>(&n.node);
    if (!s) return nullptr;
    if (s->id == id) return s;
    for (auto& ch : s->children)
        if (auto* r = find_split(ch, id)) return r;
    return nullptr;
}

std::optional<Seam> seam_below(const WindowNode& n, WindowId id) noexcept {
    const auto* s = std::get_if<Split>(&n.node);
    if (!s) return std::nullopt;
    for (std::size_t i = 0; i < s->children.size(); ++i) {
        if (!find_window(s->children[i], id)) continue;
        if (auto deeper = seam_below(s->children[i], id)) return deeper;
        if (s->axis == Axis::column && i + 1 < s->children.size() && is_bottom_of(s->children[i], id))
            return Seam{s->id, static_cast<int>(i)};
        return std::nullopt;
    }
    return std::nullopt;
}

void nudge(Split& s, int i, float px, float extent, float min_px) noexcept {
    const std::size_t n = s.children.size();
    if (i < 0 || static_cast<std::size_t>(i) + 1 >= n || extent <= 0) return;
    s.weights.resize(n, 1.f);
    for (auto& w : s.weights) if (w <= 0.f) w = 1.f;
    const float total = std::accumulate(s.weights.begin(), s.weights.end(), 0.f);
    const float per_px = total / extent;
    const auto a = static_cast<std::size_t>(i), b = a + 1;
    const float pair = s.weights[a] + s.weights[b];
    const float floor_w = per_px * min_px;
    if (pair <= 2 * floor_w) return;
    const float na = std::clamp(s.weights[a] + per_px * px, floor_w, pair - floor_w);
    s.weights[a] = na;
    s.weights[b] = pair - na;
}

void balance(Split& s) noexcept { s.weights.assign(s.children.size(), 1.f); }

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

} // namespace eemacs::gui
