#include <eemacs/gui/widgets/frame/window_tree/window/media/media_panel/media_panel.hpp>

#include <algorithm>
#include <cmath>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/switch/switch.hpp>

namespace eemacs::gui {

int MediaPanel::fits(const MediaState& s, mayag::Vec2 pane) noexcept {
    const float k = Media::larger(s.whole, pane), room = Media::bar(pane, s.whole).origin.y - 8 * k - 12 - (kHead + 10) * k;
    return std::clamp(std::min(kMost, static_cast<int>(room / (kRow * k))), 1, std::max(1, static_cast<int>(s.rows.size())));
}
mayag::Rect MediaPanel::place(const MediaState& s, mayag::Vec2 pane) noexcept {
    const float k = Media::larger(s.whole, pane), w = std::min(kWidth * k, pane.x - 16), h = (static_cast<float>(fits(s, pane)) * kRow + kHead + 10) * k;
    const mayag::Rect b = Media::bar(pane, s.whole);
    return {std::round(std::max(8.0f, b.right() - w)), std::round(b.origin.y - 8 * k - h), std::round(w), std::round(h)};
}

Node MediaPanel::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::Align;
    using Kind = MediaState::Row::Kind;
    const Look& l = look;
    const auto& s = *state;
    const float k = larger, row_h = kRow * k, small = (l.ui_small + 0.5f) * k, wide = extent.x - 16 * k;
    const auto target = [&](std::uint16_t row, std::uint8_t op) { return Target{target::MediaSet{window, row, op}}; };
    const auto words = [&](std::string t, auto ink) { return (text_owned(std::move(t)) | font(small) | fg(ink) | ellipsis | shrink() | min_size(0, 0)).build(); };

    std::vector<Node> tabs;
    static constexpr const char* kNames[] = {"Subtitles", "Sound", "Picture", "Playing"};
    const auto now = static_cast<std::uint16_t>(static_cast<int>(s.panel) - 1);
    for (std::uint16_t i = 0; i < 4; ++i) {
        if (!s.now->film() && (i == 0 || i == 2)) continue;
        const bool on = i == now;
        tabs.push_back((h(node((text_owned(std::string(kNames[i])) | font(small) | weight(on ? mayag::FontWeight::semi_bold : mayag::FontWeight::regular) | fg(on ? face::fg_default : face::fg_dim)).build())) |
                        height(26 * k) | pad(0, 10 * k) | center | radius(corner(7 * k)) | bg(face::fade(face::fg_default, on ? 0.12f : 0.0f)) | pointer_cursor |
                        eemacs::gui::on(target(static_cast<std::uint16_t>(kTabs + i), 0)) | role(mayag::a11y::Role::tab) | label(kNames[i])).build());
    }
    std::vector<Node> rows;
    rows.push_back((h_list(std::move(tabs), 2 * k) | align(Align::center) | size(wide, (kHead - 8) * k)).build());

    const int seen = std::max(1, static_cast<int>((extent.y - (kHead + 10) * k) / row_h + 0.5f)), first = std::clamp(s.panel_top, 0, std::max(0, static_cast<int>(s.rows.size()) - seen));
    for (int i = first; i < std::min(static_cast<int>(s.rows.size()), first + seen); ++i) {
        const auto& r = s.rows[static_cast<std::size_t>(i)];
        const auto id = static_cast<std::uint16_t>(i);
        const auto button = [&](Icon icon, std::uint8_t op, std::string tip) {
            return IconButton{.icon = icon, .glyph = 12 * k, .box = {24 * k, 24 * k}, .ink = face::fg_default, .target = target(id, op), .tip = std::move(tip), .enabled = r.can}.view(c);
        };
        if (r.kind == Kind::heading) {
            rows.push_back((h(node((text_owned(r.label) | font(small - 1) | weight(mayag::FontWeight::semi_bold) | fg(face::fg_dim)).build())) | align(Align::center) | pad(0, 8 * k) | size(wide, row_h)).build());
            continue;
        }
        std::vector<Node> cells;
        if (r.kind == Kind::choice)
            cells.push_back((h(node(r.on ? mayag::dsl::icon(c, Icon::check, 13 * k, mayag::Color<mayag::Srgb>(face::fg_accent)) : (box() | size(1, 1)).build())) | center | size(18 * k, row_h)).build());
        cells.push_back(words(r.label, r.can ? face::fg_default : face::fg_dim));
        cells.push_back((box() | grow(1)).build());
        if (r.kind == Kind::step) {
            cells.push_back(button(Icon::minus, 1, r.less));
            cells.push_back(Chip{.look = l, .target = target(id, 3), .tip = r.on ? "Back to How It Was" : "", .height = 24 * k, .pad_x = 2 * k, .label = r.label + ": " + r.value}
                                .view(c, (h(node(words(r.value, r.on ? face::fg_accent : face::fg_default))) | center | width(78 * k)).build()));
            cells.push_back(button(Icon::plus, 2, r.more));
        } else if (r.kind == Kind::flag) cells.push_back(Switch{.on = r.on, .label = ""}.view(c));
        else if (r.kind == Kind::inks)
            for (std::uint8_t j = 0; j < static_cast<std::uint8_t>(std::min<std::size_t>(r.inks.size(), 8)); ++j) {
                const auto v = r.inks[j];
                const bool chosen = r.ink == static_cast<int>(j);
                cells.push_back((h(node((box() | size(14 * k, 14 * k) | radius(7 * k) | bg(mayag::rgb8(static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v)))).build())) |
                                 center | size(22 * k, 22 * k) | radius(11 * k) | border(1.5f * k, chosen ? face::fg_accent : face::fade(face::fg_default, 0.0f)) | pointer_cursor |
                                 eemacs::gui::on(target(id, static_cast<std::uint8_t>(8 + j))) | role(mayag::a11y::Role::button) | label("Colour " + std::to_string(j + 1))).build());
            }
        else if (!r.value.empty()) cells.push_back(words(r.value, face::fg_dim));
        auto line = h_list(std::move(cells), 4 * k) | align(Align::center) | pad(0, 8 * k) | size(wide, row_h) | radius(corner(7 * k));
        const bool whole_row = r.can && (r.kind == Kind::choice || r.kind == Kind::act || r.kind == Kind::flag);
        if (whole_row)
            rows.push_back((std::move(line) | hovered(bg(face::bg_hover)) | pointer_cursor | eemacs::gui::on(target(id, 0)) | role(mayag::a11y::Role::button) | label(r.label)).build());
        else rows.push_back(std::move(line).build());
    }
    if (static_cast<int>(s.rows.size()) > seen) {   // there is more: how far down this is
        const float all = static_cast<float>(s.rows.size()), track = static_cast<float>(seen) * row_h, thumb = std::max(20 * k, track * static_cast<float>(seen) / all);
        Node list = (v_list(std::move(rows)) | align(Align::center) | size(extent.x, extent.y) | pad(4 * k, 0, 6 * k, 0)).build();
        Node bar = (box() | size(3 * k, thumb) | radius(1.5f * k) | bg(face::fade(face::fg_default, 0.3f)) |
                    absolute(extent.x - 6 * k, (kHead - 4) * k + (track - thumb) * static_cast<float>(first) / std::max(1.0f, all - static_cast<float>(seen)))).build();
        return (z(node(std::move(list)), node(std::move(bar))) | size(extent.x, extent.y) | radius(corner(12 * k)) | sheet::popup | eemacs::gui::on(Target{target::MediaPart{window, 3}}) |
                role(mayag::a11y::Role::group) | label("Player settings")).build();
    }
    return (v_list(std::move(rows)) | align(Align::center) | size(extent.x, extent.y) | pad(4 * k, 0, 6 * k, 0) | radius(corner(12 * k)) | sheet::popup |
            eemacs::gui::on(Target{target::MediaPart{window, 3}}) | role(mayag::a11y::Role::group) | label("Player settings")).build();
}

} // namespace eemacs::gui
