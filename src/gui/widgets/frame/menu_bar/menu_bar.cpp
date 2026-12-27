#include <eemacs/gui/widgets/frame/menu_bar/menu_bar.hpp>

#include <algorithm>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/brand_mark/brand_mark.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/frame/menu_bar/command_search/command_search.hpp>

namespace eemacs::gui {

Node MenuBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    constexpr float kSearch = 340;

    // the mark, then a chip a menu (closer together in a window too narrow for them all)
    float natural = 10 + 32 + 10;
    for (const auto& t : titles) natural += l.advance(c, t, l.ui) + 18 + 1;
    const float pad_x = natural > c.size.x ? 5.0f : 9.0f;
    std::vector<Node> left;
    left.push_back((h(node(BrandMark{.size = std::round(l.menu_h * 0.66f)}.view(c))) | margin(0, 8, 0, 4)).build());
    for (std::size_t i = 0; i < titles.size(); ++i) {
        const MenuId id = i < ids.size() ? ids[i] : MenuId{static_cast<std::uint8_t>(i)};
        const bool is_open = open == id;
        left.push_back(Chip{.look = l, .target = target::MenuTitle{id}, .pad_x = pad_x, .pad_y = 3, .selected = is_open,
                            .label = titles[i], .role = mayag::a11y::Role::menu_item}
                           .view(c, (text_owned(titles[i]) | font(l.ui) | fg(is_open ? face::fg_default : face::fg_dim)).build()));
    }

    // the search box, centred in the window, not in what the menus leave: a
    // menu that comes and goes with the file's language must not move it
    float left_w = 10 + 32;
    for (const auto& t : titles) left_w += l.advance(c, t, l.ui) + 18 + 1;
    const float gap_w = std::max(12.0f, (c.size.x - kSearch) / 2 - left_w);
    // ...and in a narrow window (a third of a tiled screen) it takes what the
    // menus leave: shorter, then without its keys, then only its icon
    const float fits = std::min(kSearch, c.size.x - left_w - gap_w - 10);
    std::vector<Node> bar;
    bar.push_back((h_list(std::move(left), 1) | align(mayag::Align::center)).build());
    if (search && fits >= 28) {
        bar.push_back((box() | size(gap_w, 1)).build());
        bar.push_back(CommandSearch{.look = l, .hint = search_hint, .keys = search_keys, .width = fits}.view(c));
    }
    bar.push_back(spacer().build());
    bar.push_back((text_owned(status) | font(l.ui_small) | fg(face::fg_faint)).build());
    return (h_list(std::move(bar)) | height(l.menu_h) | width(pct(100)) | pad(0, 10) | align(mayag::Align::center) |
            bg(face::bg_frame) | role(mayag::a11y::Role::group) | label("menu bar"))
        .build();
}

} // namespace eemacs::gui
