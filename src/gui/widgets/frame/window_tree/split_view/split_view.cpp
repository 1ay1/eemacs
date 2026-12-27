#include <eemacs/gui/widgets/frame/window_tree/split_view/split_view.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/widgets/frame/window_tree/divider/divider.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window_tree.hpp>

namespace eemacs::gui {

Node TreeNodeView::view(const Ctx& c) const {
    using namespace mayag::dsl;
    if (!node) return (box() | size(0, 0)).build();
    if (const auto* w = std::get_if<Window>(&node->node)) {
        if (w->look.theme) return w->view(c);   // (the frame gave it its look already)
        Window own = *w;
        own.look = look;
        return own.view(c);
    }
    return SplitView{.split = &std::get<Split>(node->node), .look = look}.view(c);
}

Node SplitView::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    if (!split) return (box() | size(0, 0)).build();
    const Split& s = *split;
    const Look& l = look;
    const auto weight = [&](std::size_t i) { return i < s.weights.size() && s.weights[i] > 0.f ? s.weights[i] : 1.f; };
    std::vector<Node> kids;
    for (std::size_t i = 0; i < s.children.size(); ++i) {
        // side by side: always; stacked: where no mode line is there to drag (a beginner's frame)
        if (i > 0 && (s.axis == Axis::row || l.plain))
            kids.push_back(Divider{.split = s.id, .index = static_cast<std::uint8_t>(i - 1), .stacked = s.axis != Axis::row}.view(c));
        // A zero basis + grow(weight) gives exact proportions, independent of content.
        Node child = TreeNodeView{.node = &s.children[i], .look = l}.view(c);
        kids.push_back(s.axis == Axis::row
            ? (h(node(std::move(child))) | width(pct(0)) | grow(weight(i)) | min_size(0, 0)).build()
            : (v(node(std::move(child))) | height(pct(0)) | grow(weight(i)) | min_size(0, 0)).build());
    }
    const std::uint64_t id = encode(target::Split{s.id});
    if (s.extent) c.track(*s.extent, id);
    auto stack = s.axis == Axis::row ? h_list(std::move(kids)) : v_list(std::move(kids));
    return (std::move(stack) | grow() | min_size(0, 0) | on(target::Split{s.id})).build();
}

} // namespace eemacs::gui
