#include <eemacs/gui/widgets/frame/popup/menu/menu_item/menu_item.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

namespace eemacs::gui {

Node MenuItem::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const menu::Item& it = item;
    const bool sel = selected && it.enabled;
    std::vector<Node> cells;
    if (marks) {
        Node mark = it.check == menu::Check::on ? icon(c, Icon::check, 13, Rgb_(face::fg_accent))
                  : it.check == menu::Check::radio_on
                      ? (h(box() | size(6, 6) | radius(3) | bg(face::fg_accent)) | size(14, 14) | center |
                         radius(corner(7)) | border(1.5f, face::fg_accent)).build()
                  : it.check == menu::Check::radio_off
                      ? (box() | size(14, 14) | radius(7) | border(1.5f, face::fg_faint)).build()
                      : (box() | size(14, 14)).build();
        cells.push_back((h(node(std::move(mark))) | pad(0, 8, 0, 0)).build());
    }
    cells.push_back((text_owned(it.label) | font(l.ui) | fg(it.enabled ? face::fg_default : face::fg_faint)).build());
    // Never `width(pct(100))` in a popup: overlays are measured against the
    // WINDOW, so a percentage spans the whole screen. Rows stretch to the
    // menu's own width by default.
    cells.push_back((spacer() | min_size(28, 0)).build());
    if (!it.keys.empty())
        cells.push_back((text_owned(it.keys) | font(l.ui_small) | monospace | tracking(0.2f) | fg(sel ? face::fg_dim : face::fg_faint))
                            .build());
    if (it.submenu) cells.push_back(icon(c, Icon::chevron_right, 12, Rgb_(face::fg_faint)));
    return ListRow{.look = l, .target = target::MenuItem{menu, index}, .height = l.row_h - 2, .gap = 0, .pad_l = l.pad + 2,
                   .pad_r = l.pad, .selected = sel, .enabled = it.enabled, .label = it.label,
                   .role = mayag::a11y::Role::menu_item}
        .view(c, std::move(cells));
}

} // namespace eemacs::gui
