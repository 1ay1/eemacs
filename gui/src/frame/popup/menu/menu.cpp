#include <eemacs/gui/frame/popup/menu/menu.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

namespace {
template <class... F> struct overloaded : F... { using F::operator()...; };
}

Node Menu::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    std::vector<Node> rows;
    for (std::size_t k = 0; k < entries.size(); ++k) {
        const int i = static_cast<int>(k);
        rows.push_back(std::visit(overloaded{
            [&](const menu::Item& it) -> Node {
                const bool sel = selected == i && it.enabled;
                Node mark = it.check == menu::Check::on ? icon(c, Icon::check, 13, Rgb_(face::fg_accent))
                          : it.check == menu::Check::radio_on
                              ? (h(box() | size(6, 6) | radius(3) | bg(face::fg_accent)) | size(14, 14) | center |
                                 radius(7) | border(1.5f, face::fg_accent)).build()
                          : it.check == menu::Check::radio_off
                              ? (box() | size(14, 14) | radius(7) | border(1.5f, face::fg_faint)).build()
                              : (box() | size(14, 14)).build();
                std::vector<Node> cells;
                cells.push_back(std::move(mark));
                cells.push_back((text_owned(it.label) | font(l.ui) | fg(it.enabled ? face::fg_default : face::fg_faint))
                                    .build());
                cells.push_back(spacer().build());
                if (!it.keys.empty())
                    cells.push_back((text_owned(it.keys) | font(l.ui_small) | monospace | fg(face::fg_faint)).build());
                if (it.submenu) cells.push_back(icon(c, Icon::chevron_right, 12, Rgb_(face::fg_faint)));
                auto row = h_list(std::move(cells), 9) | height(l.row_h) | pad(0, 10) | width(pct(100)) |
                           align(mayag::Align::center) | role(mayag::a11y::Role::menu_item) | label(it.label);
                if (!it.enabled) return (std::move(row) | opacity(0.55f)).build();
                const Target t = target::MenuItem{id, static_cast<std::uint8_t>(k)};
                return sel ? (std::move(row) | sheet::row | bg(face::bg_selected) | on(t)).build()
                           : (std::move(row) | sheet::row | on(t)).build();
            },
            [&](const menu::Separator&) -> Node {
                return (box() | height(1) | width(pct(100)) | bg(face::line_border) | margin(4, 6)).build();
            },
            [&](const menu::Header& hd) -> Node {
                return (text_owned(hd.label) | font(l.ui_small - 0.5f) | semibold | tracking(0.5f) |
                        fg(face::fg_faint) | pad(6, 10, 2, 10)).build();
            },
        }, entries[k]));
    }
    return (v_list(std::move(rows)) | pad(5) | min_size(240, 0) | radius(l.radius_lg) | sheet::popup |
            role(mayag::a11y::Role::menu))
        .build();
}

} // namespace eemacs::gui
