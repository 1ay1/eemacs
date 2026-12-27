#include <eemacs/gui/widgets/frame/window_tree/window/text_area/squiggle/squiggle.hpp>

#include <algorithm>
#include <cmath>

namespace eemacs::gui {

Node Squiggle::view(const Ctx&) const {
    using namespace mayag::dsl;
    mayag::Style st;
    st.layout.width = mayag::px(width);
    st.layout.height = mayag::px(4.0f);
    // the colour rides in the node's own style, so the theme resolves it
    st.text.color = mayag::Color<mayag::Srgb>(ink);
    st.text.set |= mayag::text_bits::color;
    Node wave = Node::make_canvas(
        [](mayag::DrawList& dl, const mayag::Rect& f, const void* u) {
            const auto col = static_cast<const mayag::Style*>(u)->text.color;
            const float k = f.size.y / 4.0f;   // device pixels a point
            const float wave_ = 6.0f * k, amp = 1.15f * k, mid = f.origin.y + f.size.y / 2, end = f.origin.x + f.size.x;
            constexpr int kSteps = 8;
            mayag::Vec2 prev{f.origin.x, mid};
            for (int i = 1; prev.x < end; ++i) {
                const float x = std::min(end, f.origin.x + wave_ * static_cast<float>(i) / kSteps);
                const mayag::Vec2 at_{x, mid - amp * std::sin(6.28318531f * (x - f.origin.x) / wave_)};
                dl.line(prev, at_, 1.1f * k, col);
                prev = at_;
            }
        },
        static_cast<const void*>(nullptr), std::move(st));
    return (h(node(std::move(wave))) | absolute(at.x, at.y)).build();
}

} // namespace eemacs::gui
