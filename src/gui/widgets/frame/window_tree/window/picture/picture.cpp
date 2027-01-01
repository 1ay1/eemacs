#include <eemacs/gui/widgets/frame/window_tree/window/picture/picture.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

namespace {
/// The room left around a picture, and for the bar: none on the whole screen.
[[nodiscard]] float margin(const DocState& d) { return d.whole ? 0.0f : 32.0f; }
[[nodiscard]] float below(const DocState& d) { return d.whole ? 0.0f : 36.0f; }

/// `natural` whole in the pane, and no larger than it is.
[[nodiscard]] float inside(const DocState& d, mayag::Vec2 natural, mayag::Vec2 pane) {
    const float whole = std::min(std::max(40.0f, pane.x - 2 * margin(d)) / natural.x, std::max(40.0f, pane.y - 2 * margin(d) - below(d)) / natural.y);
    return std::min(whole, d.drawing ? std::max(1.0f, 320.0f / std::max(natural.x, natural.y)) : 1.0f);
}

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

double Picture::clock() noexcept { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

float Picture::fit(const DocState& d, mayag::Vec2 pane) noexcept {
    if (d.natural.x <= 0 || d.natural.y <= 0 || pane.x <= 0 || pane.y <= 0) return 1;
    return inside(d, d.natural, pane);
}

float Picture::fill(const DocState& d, mayag::Vec2 pane) noexcept {
    if (d.natural.x <= 0 || d.natural.y <= 0 || pane.x <= 0 || pane.y <= 0) return 1;
    return std::clamp(std::max(pane.x / d.natural.x, pane.y / d.natural.y), 0.05f, 32.0f);
}

std::string Picture::trouble(const DocState& d) {
    if (d.written == 0 && d.bytes == 0) return "This file is gone, or it may not be read";
    if (d.bytes == 0) return "This file is empty";
    if (d.format.empty()) return "This isn't a picture, or not of a kind that is known here";
    // (read by the system's libraries: which of the two it is, they don't say)
    const bool ours = d.format == "PNG" || d.format == "JPEG" || d.format == "GIF" || d.format == "BMP" || d.format == "ICO" || d.format == "SVG" || d.format == "XPM" || d.format == "XBM" || d.format == "PNM";
    return "This " + d.format + (ours ? " is damaged or cut short: there is nothing in it to show" : " can't be shown: it is damaged, or the library that reads it isn't installed");
}

mayag::Vec2 Picture::origin(const DocState& d, mayag::Vec2 pane) noexcept {
    const float k = scale(d, pane);
    return {margin(d) + std::max(0.0f, (pane.x - 2 * margin(d) - d.natural.x * k) / 2), margin(d) + std::max(0.0f, (pane.y - 2 * margin(d) - below(d) - d.natural.y * k) / 2)};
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

int Picture::across(mayag::Vec2 pane) noexcept { return std::max(1, static_cast<int>((pane.x - 24) / kCellW)); }
mayag::Vec2 Picture::cell_at(const PictureGrid&, mayag::Vec2 pane, int i) noexcept {
    const int n = across(pane);
    return {std::max(0.0f, (pane.x - static_cast<float>(n) * kCellW) / 2) + static_cast<float>(i % n) * kCellW, 12 + static_cast<float>(i / n) * kCellH};
}
std::pair<int, int> Picture::in_sight(const PictureGrid& g, mayag::Vec2 pane) noexcept {
    if (!g.names || pane.y <= 0) return {0, 0};
    // (half a pane more either way: a flick doesn't come to empty rows)
    const int n = across(pane), all = static_cast<int>(g.names->size());
    const int first = std::max(0, static_cast<int>((g.scroll->offset.y - pane.y / 2) / kCellH)), last = static_cast<int>((g.scroll->offset.y + pane.y * 1.5f) / kCellH) + 1;
    return {std::min(all, first * n), std::min(all, last * n)};
}

Node PictureGlance::view(const Ctx&) const {
    using namespace mayag::dsl;
    const PictureGrid& g = *grid;
    const mayag::Vec2 pane = g.scroll->viewport.x > 0 ? g.scroll->viewport : scroll->viewport;
    const int all = g.names ? static_cast<int>(g.names->size()) : 0, n = Picture::across(pane);
    std::vector<Node> cells;
    cells.push_back((box() | size(std::max(1.0f, pane.x), 24 + Picture::kCellH * static_cast<float>((all + n - 1) / n))).build());
    const auto [from, to] = Picture::in_sight(g, pane);
    for (int i = from; i < to; ++i) {
        const auto at = Picture::cell_at(g, pane, i);
        const std::string& name = (*g.names)[static_cast<std::size_t>(i)];
        const auto it = g.thumbs.find(i);
        Node small = it == g.thumbs.end() ? (box() | size(160, 160) | radius(corner(8)) | bg(face::fade(face::fg_default, 0.05f))).build()
                     : it->second == 0    ? (h(text<"Can't be shown"> | font(look.ui_small) | fg(face::fg_dim)) | center | size(160, 160)).build()
                                          : (mayag::dsl::image(it->second) | size(160, 160)).build();
        auto cell = v(node(std::move(small)), node((h(text_owned(name) | font(look.ui_small) | fg(i == g.at ? face::fg_default : face::fg_dim) | ellipsis) | width(160) | justify(mayag::Justify::center) | clip).build())) |
                    gap(5) | pad(6) | size(Picture::kCellW - 12, Picture::kCellH - 8) | radius(corner(10)) | pointer_cursor | on(target::PictureAt{window, static_cast<std::uint32_t>(i)}) |
                    absolute(at.x + 6, at.y) | role(mayag::a11y::Role::button) | label(name);
        cells.push_back(i == g.at ? (std::move(cell) | bg(face::fade(face::fg_accent, 0.22f))).build() : (std::move(cell) | hovered(bg(face::fade(face::fg_default, 0.06f)))).build());
    }
    return (v(node((z(std::move(cells))).build())) | mayag::dsl::scroll(*g.scroll, mayag::ScrollAxis::vertical) | size(mayag::pct(100), mayag::pct(100)) | clip |
            on(target::TextArea{window}) | bg(active ? face::bg_window : face::bg_window_dim) | role(mayag::a11y::Role::group) | label("pictures of this folder")).build();
}

Node Picture::view(const Ctx& c) const {
    using namespace mayag::dsl;
    if (doc->grid) return PictureGlance{.window = window, .look = look, .scroll = scroll, .grid = doc->grid, .active = active}.view(c);
    const Look& l = look;
    const bool whole = doc->whole, still = whole && clock() - doc->moved >= kStill;
    const float kMargin = margin(*doc), kBarH = below(*doc);
    const mayag::Vec2 pane = scroll->viewport;
    const DocPicture* best = nullptr;   // the sharpest there is so far
    bool failed = false;
    for (const auto& [name, p] : doc->pictures) {
        if (p.handle && (!best || p.w > best->w)) best = &p;
        failed |= p.failed;
    }
    // what was here stays until the size of this one is known; the same one, turned, until it is there
    const auto* before = best || failed || !doc->before || doc->before->natural.x <= 0 || (doc->natural.x > 0 && !doc->before->same) ? nullptr : &*doc->before;
    const bool coming = !best && !before && !failed && doc->natural.x > 0;   // (its place is kept, as large as it will be)
    const float k = scale(*doc, pane), drawn = before ? inside(*doc, before->natural, pane) : k;
    const mayag::Vec2 natural = before ? before->natural : doc->natural;
    const float wide = std::max(1.0f, std::round(natural.x * drawn)), tall = std::max(1.0f, std::round(natural.y * drawn));

    Node shown = box().build();
    if (failed && !best)
        shown = (text_owned(trouble(*doc)) | font(l.ui) | fg(face::fg_dim)).build();
    else if (coming && pane.x > 0)
        shown = (box() | size(wide, tall) | bg(face::fade(face::fg_default, 0.05f))).build();
    else if ((best || before) && pane.x > 0) {
        std::vector<Node> on_it;
        if (doc->ground == 0) on_it.push_back(Checkers{.look = l, .size = {wide, tall}}.view(c));
        const bool squares = best && doc->sharp && k >= 2;
        // (all of it as squares: the smooth one would show around their edges)
        if (!squares || doc->sharp->of.width() < doc->natural.x || doc->sharp->of.height() < doc->natural.y)
            on_it.push_back((mayag::dsl::image(best ? best->handle : before->handle) | size(wide, tall)).build());
        if (squares)   // (its pixels as squares, over the smooth one)
            on_it.push_back((mayag::dsl::image(doc->sharp->handle) | size(doc->sharp->of.width() * k, doc->sharp->of.height() * k) |
                             absolute(doc->sharp->of.origin.x * k, doc->sharp->of.origin.y * k)).build());
        auto whole_one = z(std::move(on_it)) | size(wide, tall);
        shown = whole ? std::move(whole_one).build() : (std::move(whole_one) | border(1, face::line_border)).build();
    }
    Node room = (h(node(std::move(shown))) | min_size(std::max(pane.x, wide + 2 * kMargin), std::max(pane.y, tall + 2 * kMargin + kBarH)) |
                 pad(kMargin, kMargin, kMargin + kBarH, kMargin) | center).build();

    std::vector<Node> layers;
    layers.push_back((v(node(std::move(room))) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::both) | size(mayag::pct(100), mayag::pct(100)) | clip |
                      on(target::TextArea{window}) | cursor(still ? mayag::CursorShape::none : mayag::CursorShape::arrow)).build());
    const float big = whole ? std::clamp(pane.y / 1000, 1.0f, 2.0f) : 1.0f;   // (a screen is looked at from further away)
    const bool roomy = pane.x > 560 * big, beside = roomy && doc->among > 1;
    const std::string count = std::to_string(doc->place) + " of " + std::to_string(doc->among);
    const float count_w = 20.0f + 7.0f * static_cast<float>(count.size());
    const float bar_w = big * (176.0f + (beside ? 108.0f + count_w : 0.0f) + (roomy ? 168.0f : 0.0f) + (doc->drawing ? 44.0f : 0.0f) + (doc->playing ? 44.0f : 0.0f) + (doc->slides ? 44.0f : 0.0f));
    const float bar_h = 36 * big;
    if (pane.x > bar_w + 16 && pane.y > 120 && (best || before || coming || failed) && !still) {
        const auto button = [&](Icon i, Do what, std::string_view tip, std::string_view keys, bool can = true) {
            return IconButton{.icon = i, .glyph = 14 * big, .box = {28 * big, 28 * big}, .target = target::PaneAct{window, what}, .tip = std::string(tip), .keys = std::string(keys), .enabled = can}.view(c);
        };
        Node percent = Chip{.look = l, .target = target::PaneAct{window, Do::pic_full}, .tip = "Show it at its own size", .height = 28 * big, .pad_x = 4 * big,
                            .label = "Zoom"}
                           .view(c, (h(text_owned(std::to_string(std::max(1, static_cast<int>(std::lround(k * 100)))) + "%") | font(l.ui_small * big) |
                                       fg(face::fg_default)) | width(48 * big) | center).build());
        std::vector<Node> cells;
        if (beside) {
            cells.push_back(button(Icon::chevron_left, Do::pic_before, doc->place > 1 ? "The One Before" : "This is the first in its folder", "P", doc->place > 1));
            cells.push_back((h(text_owned(count) | font(l.ui_small * big) | fg(face::fg_dim)) | width(count_w * big) | center).build());
            cells.push_back(button(Icon::chevron_right, Do::pic_after, doc->place < doc->among ? "The Next One" : "This is the last in its folder", "N", doc->place < doc->among));
            cells.push_back(button(Icon::layout, Do::pic_grid, "All of This Folder", "G"));
            cells.push_back(Hairline{.down = true, .length = 16 * big}.view(c));
        }
        cells.push_back(button(Icon::minus, Do::pic_out, "Zoom Out", "Ctrl+-"));
        cells.push_back(std::move(percent));
        cells.push_back(button(Icon::plus, Do::pic_in, "Zoom In", "Ctrl+="));
        cells.push_back(Hairline{.down = true, .length = 16 * big}.view(c));
        cells.push_back(button(Icon::panel_bottom, Do::pic_fit, "Fit in the Window", "Ctrl+0"));
        if (doc->playing) {
            const auto bar = [&] { return node((box() | size(2.5f * big, 10 * big) | radius(1) | bg(face::fg_dim)).build()); };
            Node mark = *doc->playing ? (h(bar(), bar()) | gap(3 * big)).build() : mayag::dsl::icon(c, Icon::play, 14 * big, mayag::Color<mayag::Srgb>(face::fg_dim));
            cells.push_back(Hairline{.down = true, .length = 16 * big}.view(c));
            cells.push_back(Chip{.look = l, .target = target::PaneAct{window, Do::pic_play}, .tip = *doc->playing ? "Pause" : "Play", .keys = "Space",
                                 .height = 28 * big, .pad_x = 4 * big, .label = *doc->playing ? "Pause" : "Play"}
                                .view(c, (h(node(std::move(mark))) | size(20 * big, 28 * big) | center).build()));
        }
        if (doc->slides) {
            cells.push_back(Hairline{.down = true, .length = 16 * big}.view(c));
            cells.push_back(button(*doc->slides ? Icon::pause : Icon::play, Do::pic_slides, *doc->slides ? "Pause the Slideshow" : "Go On", "Space"));
        }
        if (doc->drawing) {   // an SVG is text too
            cells.push_back(Hairline{.down = true, .length = 16 * big}.view(c));
            cells.push_back(button(Icon::file_code, Do::pic_text, "Edit as Text", "Ctrl+Shift+V"));
        }
        if (roomy) {
            cells.push_back(Hairline{.down = true, .length = 16 * big}.view(c));
            cells.push_back(button(Icon::undo, Do::pic_left, "Turn Left", "Shift+R"));
            cells.push_back(button(Icon::refresh, Do::pic_right, "Turn Right", "R"));
            cells.push_back(button(Icon::info, Do::pic_info, "About This Picture", "I"));
            cells.push_back(button(whole ? Icon::minimize : Icon::maximize, Do::pic_whole, whole ? "Leave the Whole Screen" : "The Whole Screen", "F"));
            cells.push_back(button(Icon::more, Do::pic_more, "More", ""));
        }
        layers.push_back((h_list(std::move(cells), 3 * big) | align(mayag::Align::center) | justify(mayag::Justify::center) | size(bar_w, bar_h) |
                          radius(corner(18 * big)) | sheet::popup | absolute(std::round((pane.x - bar_w) / 2), std::round(pane.y - bar_h - 18)) |
                          role(mayag::a11y::Role::group) | label("Zoom")).build());
    }
    // ── what its file says of itself ──
    if (doc->info && doc->about && pane.x > 340 && pane.y > 160) {
        std::vector<Node> rows;
        for (const auto& [what, is] : *doc->about)
            rows.push_back((v(node((text_owned(what) | font(l.ui_small) | fg(face::fg_dim)).build()), node((text_owned(is) | font(l.ui) | fg(face::fg_default) | wrap_text).build())) |
                            gap(1) | width(mayag::pct(100))).build());
        if (!doc->pixel.empty())
            rows.push_back((v(node((text<"Under the pointer"> | font(l.ui_small) | fg(face::fg_dim)).build()), node((text_owned(doc->pixel) | font(l.ui) | fg(face::fg_default) | wrap_text).build())) |
                            gap(1) | width(mayag::pct(100))).build());
        layers.push_back((v_list(std::move(rows), 9) | width(260) | pad(14, 16) | radius(corner(12)) | sheet::popup | absolute(pane.x - 260 - 16, 16) |
                          role(mayag::a11y::Role::group) | label("About this picture")).build());
    }
    // ── what a key did, for a moment ──
    if (!doc->said.empty() && clock() - doc->said_at < kSaid)
        layers.push_back((h(node((text_owned(doc->said) | font((l.ui + 3) * big) | weight(mayag::FontWeight::semi_bold) | fg(face::fg_default)).build())) | pad(8, 14) | radius(corner(10)) |
                          sheet::popup | absolute(20, 20)).build());
    auto all = z(std::move(layers)) | grow() | min_size(0, 0) | clip | role(mayag::a11y::Role::group) | label("picture");
    if (const bool black = doc->ground == 1 || (whole && doc->ground == 0); black || doc->ground == 2) {
        const float g = black ? (whole ? 0.0f : 0.07f) : 1.0f;
        return (std::move(all) | bg(mayag::Color<mayag::Srgb>{g, g, g, 1})).build();
    }
    return (std::move(all) | bg(active ? face::bg_window : face::bg_window_dim)).build();
}

} // namespace eemacs::gui
