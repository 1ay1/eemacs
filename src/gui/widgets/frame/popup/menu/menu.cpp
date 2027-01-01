#include <eemacs/gui/widgets/frame/popup/menu/menu.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>

namespace eemacs::gui {

namespace {
template <class... F> struct overloaded : F... { using F::operator()...; };
constexpr float kSeparatorH = 11.0f, kMoreH = 16.0f;
}

void Menu::reveal(const std::vector<menu::Entry>& entries, int k, const Look& l, mayag::ScrollState& s) {
    // what isn't an item or a line is a heading: they share the height that is left
    float known = 0, before = 0;
    int heads = 0, heads_before = 0;
    for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
        const auto& e = entries[static_cast<std::size_t>(i)];
        const bool head = std::holds_alternative<menu::Header>(e);
        const float h = head ? 0 : std::holds_alternative<menu::Separator>(e) ? kSeparatorH : l.row_h;
        known += h, heads += head;
        if (i < k) before += h, heads_before += head;
    }
    const float head_h = heads > 0 ? std::max(0.0f, s.content.y - known) / static_cast<float>(heads) : 0;
    s.reveal(mayag::Rect{0, before + head_h * static_cast<float>(heads_before), 1, l.row_h}, l.row_h);
}

Node Menu::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    // Reserve the check column only when some item can show a mark, so a
    // plain menu (File, Edit) isn't indented by an empty gutter.
    const bool marks = std::ranges::any_of(entries, [](const menu::Entry& e) {
        const auto* it = std::get_if<menu::Item>(&e);
        return it && it->check != menu::Check::none;
    });
    std::vector<Node> rows;
    for (std::size_t k = 0; k < entries.size(); ++k) {
        rows.push_back(std::visit(overloaded{
            [&](const menu::Item& it) -> Node {
                return MenuItem{.look = l, .menu = id, .index = static_cast<std::uint8_t>(k), .item = it,
                                .selected = selected == static_cast<int>(k), .marks = marks}.view(c);
            },
            [&](const menu::Separator&) -> Node {
                return (h(node(Hairline{.grow = true, .ink = face::fade(face::fg_default, 0.08f)}.view(c))) | pad(5, l.pad)).build();
            },
            [&](const menu::Header& hd) -> Node {
                return (text_owned(hd.label) | font(l.ui_small - 1.0f) | semibold | tracking(0.4f) |
                        fg(face::hush) | pad(k == 0 ? 6 : 8, l.pad, 4, l.pad)).build();
            },
        }, entries[k]));
    }
    if (scroll) {
        const float room = c.size.y - l.menu_h - 24;   // under the menu bar, clear of the window's edge
        const bool more = scroll->content.y > room;
        std::vector<Node> parts;
        parts.push_back((v(node(v_list(std::move(rows)).build())) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) |
                         max_size(1e6f, more ? room - kMoreH : room) | clip).build());
        if (more)
            parts.push_back((h(node(icon(c, Icon::chevron_down, 12, mayag::Color<mayag::Srgb>(face::fg_dim)))) | height(kMoreH) | center |
                             opacity(scroll->offset.y < scroll->max_offset.y - 0.5f ? 1.0f : 0.0f)).build());
        rows = std::move(parts);
    }
    return Surface{.look = l, .min_w = 220, .role = mayag::a11y::Role::menu}.view(c, std::move(rows));
}

} // namespace eemacs::gui
