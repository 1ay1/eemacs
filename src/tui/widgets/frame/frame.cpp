#include <eemacs/tui/widgets/frame/frame.hpp>

#include <algorithm>

#include <maya/core/hit.hpp>
#include <maya/device/floating.hpp>
#include <maya/dsl.hpp>

#include <eemacs/tui/core/lisp_face.hpp>

namespace eemacs::tui {

namespace {

template <class... F> struct overloaded : F... { using F::operator()...; };

[[nodiscard]] maya::Float::Side side_of(anchor::Side s) noexcept {
    switch (s) {
        case anchor::Side::below: return maya::Float::Side::Below;
        case anchor::Side::above: return maya::Float::Side::Above;
        case anchor::Side::right: return maya::Float::Side::Right;
        case anchor::Side::left:  return maya::Float::Side::Left;
        case anchor::Side::over:  return maya::Float::Side::Over;
    }
    return maya::Float::Side::Below;
}

} // namespace

std::optional<Cell> Frame::point_cell(const WindowTree& t, WindowId id) {
    const Window* w = find_window(t.root, id);
    if (!w) return std::nullopt;
    const auto r = maya::hit_rect(encode(target::TextArea{id}));
    if (!r) return std::nullopt;
    const auto off = TextArea::cursor_offset(w->vp, {r->w, r->h});
    if (!off) return std::nullopt;
    return Cell{r->x + off->x, r->y + off->y};
}

Element Frame::view() const {
    // Resolve anchors NOW: view() runs before this frame's paint, so the hit
    // registry still holds last frame's rects — exactly the layout the user
    // is looking at.
    std::vector<Placed> placed;
    for (const auto& layer : layers) {
        Popup p = layer.popup;
        std::visit([&](auto& w) { if constexpr (requires { w.ix; }) w.ix = ix; }, p);
        std::visit(overloaded{
            [&](const anchor::Below& a) {
                if (const auto r = maya::hit_rect(encode(a.target)))
                    placed.push_back({std::move(p), {r->x, r->y + r->h - 1}, anchor::Side::below, false});
            },
            [&](const anchor::AtCell& a) {
                placed.push_back({std::move(p), a.cell, a.side, false});
            },
            [&](const anchor::AtPoint& a) {
                if (const auto c = point_cell(windows, a.window))
                    placed.push_back({std::move(p), *c, anchor::Side::below, false});
            },
            [&](const anchor::BottomEdge&) {
                placed.push_back({std::move(p), {}, anchor::Side::above, true});
            },
            [&](const anchor::Centered&) {
                placed.push_back({std::move(p), {}, anchor::Side::over, false, true});
            },
            [&](const anchor::TopCentre& a) {
                placed.push_back({std::move(p), {0, a.row}, anchor::Side::over, false, false, true});
            },
        }, layer.anchor);
    }
    // child frames: at their anchor window's text origin, last frame's layout
    std::vector<PlacedChild> children;
    for (const auto& cf : child_frames)
        if (const auto r = maya::hit_rect(encode(target::TextArea{cf.anchor})))
            children.push_back({cf, {r->x + cf.dx, r->y + cf.dy}});
    return sized([self = *this, placed = std::move(placed), children = std::move(children)](int w, int h) {
        return self.render(w, h, placed, children);
    });
}

Element Frame::render(int w, int h, const std::vector<Placed>& placed, const std::vector<PlacedChild>& children) const {
    using namespace maya::dsl;
    std::vector<Element> rows;
    if (menu_bar) { MenuBar m = *menu_bar; m.ix = ix; rows.push_back(m); }
    if (tab_bar)  { TabBar t = *tab_bar;   t.ix = ix; rows.push_back(t); }
    WindowTree wt = windows;
    wt.ix = ix;
    if (sidebar && w >= 100) {
        Sidebar s = *sidebar;
        s.ix = ix;
        // the panel takes its width (never squeezed); the windows take the rest
        Element panel = maya::detail::box().shrink(0.f)((maya::dsl::v(Element(s)) | width(s.width)).build());
        Element body = (maya::dsl::v(Element(wt)) | grow(1)).build();
        rows.push_back((maya::dsl::h(std::move(panel), std::move(body)) | grow(1)).build());
    } else {
        rows.push_back(wt);
    }
    EchoArea ea = echo;
    ea.ix = ix;
    rows.push_back(ea);
    Element base = (v(std::move(rows)) | width(w) | height(h)).build();

    std::vector<maya::Float> floats;
    int z = 0;
    for (const auto& pc : children) {
        const auto& cf = pc.frame;
        const int cw = std::clamp(cf.width, 1, std::max(1, w - 2)), ch = std::clamp(cf.height, 1, std::max(1, h - 2));
        Element content;
        if (cf.lines) {
            std::vector<Element> text;
            for (std::size_t i = 0; i < cf.lines->lines.size() && static_cast<int>(i) < ch; ++i)
                text.push_back(FormatRow{.line = cf.lines->lines[i], .faces = cf.lines->faces, .base = Face::popup,
                                         .cursor = static_cast<int>(i) == cf.lines->cursor_line ? cf.lines->cursor_col : -1});
            content = v(std::move(text)).build();
        } else if (cf.window) {
            Window win = *cf.window;
            win.ix = ix;
            content = Element(win);
        } else {
            continue;
        }
        Element box = maya::detail::vstack()
                          .border(maya::BorderStyle::Round, fg_of(Face::popup_border))
                          .bg(bg_of(Face::popup))((maya::dsl::v(std::move(content)) | width(cw) | height(ch)).build());
        maya::Float f{.content = std::move(box), .w = cw + 2, .h = ch + 2};
        f.cx = std::clamp(pc.cell.x, 0, std::max(0, w - cw - 2));
        f.cy = std::clamp(pc.cell.y, 0, std::max(0, h - ch - 2));
        f.side = maya::Float::Side::Over;
        f.z = z++;
        f.bg = bg_of(Face::popup);
        floats.push_back(std::move(f));
    }
    for (const auto& pl : placed) {
        Popup p = pl.popup;
        if (pl.bottom_edge)
            std::visit([&](auto& x) { if constexpr (requires { x.width = w; }) x.width = w; }, p);
        if (pl.centered)   // cards share the screen width: two side by side, up to 36 each
            std::visit([&](auto& x) {
                if constexpr (requires { x.card_w = 1; }) x.card_w = std::clamp((w - 12) / 2, 24, 36);
            }, p);
        if (pl.top_centre)   // the palette: at most 76 wide, 4 columns of air each side
            std::visit([&](auto& x) {
                if constexpr (std::is_same_v<std::decay_t<decltype(x)>, Palette>)
                    x.width = std::clamp(w - 8, 32, 76);
            }, p);
        const Extent e = std::visit([](const auto& x) { return x.extent(); }, p);
        Element content = std::visit([](const auto& x) { return x.view(); }, p);
        maya::Float f{.content = std::move(content), .w = e.w, .h = e.h};
        if (pl.centered) {
            f.cx = std::max(0, (w - e.w) / 2);
            f.cy = std::max(0, (h - e.h) / 2);
            f.side = maya::Float::Side::Over;
        } else if (pl.top_centre) {
            f.cx = std::max(0, (w - e.w) / 2);
            f.cy = std::clamp(pl.cell.y, 0, std::max(0, h - e.h));
            f.side = maya::Float::Side::Over;
        } else if (pl.bottom_edge) {
            f.cx = 0;
            f.cy = h - ea.height();
            f.side = maya::Float::Side::Above;
        } else {
            f.cx = pl.cell.x;
            f.cy = pl.cell.y;
            f.side = side_of(pl.side);
        }
        f.z = z++;
        f.bg = bg_of(Face::popup);
        floats.push_back(std::move(f));
    }
    return maya::with_floats(std::move(base), std::move(floats));
}

} // namespace eemacs::tui
