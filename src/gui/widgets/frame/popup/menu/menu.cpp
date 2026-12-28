#include <eemacs/gui/widgets/frame/popup/menu/menu.hpp>

#include <algorithm>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>

namespace eemacs::gui {

namespace {
template <class... F> struct overloaded : F... { using F::operator()...; };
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
    return Surface{.look = l, .min_w = 220, .role = mayag::a11y::Role::menu}.view(c, std::move(rows));
}

} // namespace eemacs::gui
