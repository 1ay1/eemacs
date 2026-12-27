#include <eemacs/gui/widgets/frame/window_tree/window/text_area/minimap/minimap_bars/minimap_bars.hpp>

namespace eemacs::gui {

Node MinimapBars::view(const Ctx&) const {
    mayag::Style st;
    st.layout.width = mayag::px(data ? data->w : 0.0f);
    st.layout.height = mayag::px(data ? data->h : 0.0f);
    const mayag::CanvasFn paint = [](mayag::DrawList& dl, const mayag::Rect& f, const void* u) {
        if (!u) return;
        const auto& d = *static_cast<const Bars*>(u);
        dl.fill_rects(d.bars, f.origin, {d.w > 0 ? f.width() / d.w : 1.0f, d.h > 0 ? f.height() / d.h : 1.0f});
    };
    return Node::make_canvas(paint, std::shared_ptr<const void>(data), std::move(st));
}

} // namespace eemacs::gui
