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
    // Reserve the check column only when some item can show a mark, so a
    // plain menu (File, Edit) isn't indented by an empty gutter.
    const bool marks = std::ranges::any_of(entries, [](const menu::Entry& e) {
        const auto* it = std::get_if<menu::Item>(&e);
        return it && it->check != menu::Check::none;
    });
    std::vector<Node> rows;
    for (std::size_t k = 0; k < entries.size(); ++k) {
        const int i = static_cast<int>(k);
        rows.push_back(std::visit(overloaded{
            [&](const menu::Item& it) -> Node {
                const bool sel = selected == i && it.enabled;
                Node mark = it.check == menu::Check::on ? icon(c, Icon::check, 13, Rgb_(face::fg_accent))
                          : it.check == menu::Check::radio_on
                              ? (h(box() | size(6, 6) | radius(3) | bg(face::fg_accent)) | size(14, 14) | center |
                                 radius(corner(7)) | border(1.5f, face::fg_accent)).build()
                          : it.check == menu::Check::radio_off
                              ? (box() | size(14, 14) | radius(7) | border(1.5f, face::fg_faint)).build()
                              : (box() | size(14, 14)).build();
                std::vector<Node> cells;
                if (marks) cells.push_back((h(node(std::move(mark))) | pad(0, 8, 0, 0)).build());
                cells.push_back((text_owned(it.label) | font(l.ui) | fg(it.enabled ? face::fg_default : face::fg_faint))
                                    .build());
                // Never `width(pct(100))` in a popup: overlays are measured
                // against the WINDOW, so a percentage spans the whole screen.
                // Rows stretch to the menu's own width by default.
                cells.push_back((spacer() | min_size(28, 0)).build());
                if (!it.keys.empty())
                    cells.push_back((text_owned(it.keys) | font(l.ui_small) | monospace | tracking(0.2f) |
                                     fg(sel ? face::fg_dim : face::fg_faint))
                                        .build());
                if (it.submenu) cells.push_back(icon(c, Icon::chevron_right, 12, Rgb_(face::fg_faint)));
                auto row = h_list(std::move(cells), 0) | height(l.row_h - 2) | pad(0, 10, 0, 12) |
                           align(mayag::Align::center) | role(mayag::a11y::Role::menu_item) | label(it.label);
                if (!it.enabled) return (std::move(row) | opacity(0.55f)).build();
                const Target t = target::MenuItem{id, static_cast<std::uint8_t>(k)};
                return sel ? (std::move(row) | sheet::row | bg(face::bg_selected) | on(t)).build()
                           : (std::move(row) | sheet::row | on(t)).build();
            },
            [&](const menu::Separator&) -> Node {
                return (h(box() | height(1) | grow() | bg(face::fade(face::fg_default, 0.08f))) | pad(5, 10)).build();
            },
            [&](const menu::Header& hd) -> Node {
                return (text_owned(hd.label) | font(l.ui_small - 1.0f) | semibold | tracking(0.8f) |
                        fg(face::fg_faint) | pad(k == 0 ? 6 : 8, 12, 4, 12)).build();
            },
        }, entries[k]));
    }
    return (v_list(std::move(rows)) | pad(5) | min_size(220, 0) | radius(l.radius_lg) | sheet::popup |
            role(mayag::a11y::Role::menu))
        .build();
}

} // namespace eemacs::gui
