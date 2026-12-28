#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

namespace {
constexpr float kMargin = 32, kBarH = 36;

struct Squares { std::vector<mayag::DrawList::RectFill> of; float w = 1, h = 1; };
} // namespace

Node Checkers::view(const Ctx&) const {
    const EmacsTheme& th = *look.theme;
    const float w = size.x, h = size.y;
    auto d = std::make_shared<Squares>();
    d->w = w;
    d->h = h;
    d->of.push_back({mayag::Rect{0, 0, w, h}, th.fg_default.fade(0.05f)});
    const float side = std::max(10.0f, std::max(w, h) / 80.0f);   // (never thousands of them)
    for (int row = 0; static_cast<float>(row) * side < h; ++row)
        for (int col = row % 2; static_cast<float>(col) * side < w; col += 2) {
            const float x = static_cast<float>(col) * side, y = static_cast<float>(row) * side;
            d->of.push_back({mayag::Rect{x, y, std::min(side, w - x), std::min(side, h - y)}, th.fg_default.fade(0.07f)});
        }
    mayag::Style st;
    st.layout.width = mayag::px(w);
    st.layout.height = mayag::px(h);
    return Node::make_canvas(
        [](mayag::DrawList& dl, const mayag::Rect& f, const void* u) {
            const auto& s = *static_cast<const Squares*>(u);
            dl.fill_rects(s.of, f.origin, {f.width() / s.w, f.height() / s.h});
        },
        std::shared_ptr<const void>(std::move(d)), std::move(st));
}

float Picture::fit(const DocState& d, mayag::Vec2 pane) noexcept {
    if (d.natural.x <= 0 || d.natural.y <= 0 || pane.x <= 0 || pane.y <= 0) return 1;
    const float whole = std::min(std::max(40.0f, pane.x - 2 * kMargin) / d.natural.x,
                                 std::max(40.0f, pane.y - 2 * kMargin - kBarH) / d.natural.y);
    const float most = d.drawing ? std::max(1.0f, 320.0f / std::max(d.natural.x, d.natural.y)) : 1.0f;
    return std::min(whole, most);
}

float Picture::step(float at, int by) noexcept {
    static constexpr float kSteps[] = {0.05f, 0.1f, 0.17f, 0.25f, 0.33f, 0.5f, 0.67f, 0.8f, 1, 1.25f, 1.5f, 2, 3, 4, 6, 8, 12, 16, 24, 32};
    if (by > 0) {
        for (const float s : kSteps) if (s > at * 1.01f) return s;
        return kSteps[std::size(kSteps) - 1];
    }
    for (std::size_t i = std::size(kSteps); i-- > 0;) if (kSteps[i] < at * 0.99f) return kSteps[i];
    return kSteps[0];
}

Node Picture::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const mayag::Vec2 pane = scroll->viewport;
    const DocPicture* best = nullptr;   // the sharpest there is so far
    bool failed = false;
    for (const auto& [name, p] : doc->pictures) {
        if (p.handle && (!best || p.w > best->w)) best = &p;
        failed |= p.failed;
    }
    const float k = scale(*doc, pane), wide = std::max(1.0f, std::round(doc->natural.x * k)), tall = std::max(1.0f, std::round(doc->natural.y * k));

    Node shown = box().build();
    if (failed && !best)
        shown = (text<"This picture can't be shown"> | font(l.ui) | fg(face::fg_dim)).build();
    else if (best && pane.x > 0)
        shown = (z(node(Checkers{.look = l, .size = {wide, tall}}.view(c)), mayag::dsl::image(best->handle) | size(wide, tall)) | size(wide, tall) | border(1, face::line_border) |
                 starting(opacity(0.0f)) | transition()).build();
    Node room = (h(node(std::move(shown))) | min_size(std::max(pane.x, wide + 2 * kMargin), std::max(pane.y, tall + 2 * kMargin + kBarH)) |
                 pad(kMargin, kMargin, kMargin + kBarH, kMargin) | center).build();

    std::vector<Node> layers;
    layers.push_back((v(node(std::move(room))) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::both) | size(mayag::pct(100), mayag::pct(100)) | clip |
                      on(target::TextArea{window})).build());
    const float bar_w = doc->drawing ? 220 : 176;
    if (pane.x > bar_w + 16 && pane.y > 120 && best) {
        const auto button = [&](Icon i, Do what, std::string_view tip, std::string_view keys) {
            return IconButton{.icon = i, .box = {28, 28}, .target = target::PaneAct{window, what}, .tip = std::string(tip), .keys = std::string(keys)}.view(c);
        };
        Node percent = Chip{.look = l, .target = target::PaneAct{window, Do::pic_full}, .tip = "Show it at its own size", .height = 28, .pad_x = 4,
                            .label = "Zoom"}
                           .view(c, (h(text_owned(std::to_string(std::max(1, static_cast<int>(std::lround(k * 100)))) + "%") | font(l.ui_small) |
                                       fg(face::fg_default)) | width(48) | center).build());
        std::vector<Node> cells;
        cells.push_back(button(Icon::minus, Do::pic_out, "Zoom Out", "Ctrl+-"));
        cells.push_back(std::move(percent));
        cells.push_back(button(Icon::plus, Do::pic_in, "Zoom In", "Ctrl+="));
        cells.push_back(Hairline{.down = true, .length = 16}.view(c));
        cells.push_back(button(Icon::maximize, Do::pic_fit, "Fit in the Window", "Ctrl+0"));
        if (doc->drawing) {   // an SVG is text too
            cells.push_back(Hairline{.down = true, .length = 16}.view(c));
            cells.push_back(button(Icon::file_code, Do::pic_text, "Edit as Text", "Ctrl+Shift+V"));
        }
        layers.push_back((h_list(std::move(cells), 3) | align(mayag::Align::center) | justify(mayag::Justify::center) | size(bar_w, kBarH) |
                          radius(corner(18)) | sheet::popup | absolute(std::round((pane.x - bar_w) / 2), std::round(pane.y - kBarH - 18)) |
                          role(mayag::a11y::Role::group) | label("Zoom")).build());
    }
    return (z(std::move(layers)) | grow() | min_size(0, 0) | clip | bg(active ? face::bg_window : face::bg_window_dim) |
            role(mayag::a11y::Role::group) | label("picture")).build();
}

} // namespace eemacs::gui
