#include <eemacs/gui/widgets/frame/sidebar/side_panel/side_panel.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/button/button.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/frame/sidebar/panel_row/panel_row.hpp>
#include <eemacs/gui/widgets/frame/sidebar/sidebar.hpp>

namespace eemacs::gui {

Node SidePanel::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float pw = l.sidebar_w > 0 ? l.sidebar_w : Sidebar::kWidth;

    std::vector<Node> parts;
    parts.push_back(PanelHeader{.look = l, .title = panel.title}.view(c));

    std::vector<Node> list;
    for (std::size_t k = 0; k < panel.rows.size(); ++k)
        list.push_back(PanelRow{.look = l, .index = static_cast<std::uint16_t>(k), .row = panel.rows[k], .width = pw - 13}.view(c));
    if (list.empty() && !panel.empty.empty())
        list.push_back((h(text_owned(panel.empty) | font(l.ui) | fg(face::fg_faint) | wrap_text | width(pw - 32)) | pad(8, 8)).build());
    auto body = v_list(std::move(list), 1) | pad(2, 6, 10, 6);
    parts.push_back(scroll ? (v(std::move(body)) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() | min_size(0, 0) | clip).build()
                           : (v(std::move(body)) | grow() | min_size(0, 0) | clip).build());

    // ── what the panel can do: its buttons, the first two on one line ───
    if (!panel.buttons.empty()) {
        std::vector<Node> bs;
        for (std::size_t k = 0; k < panel.buttons.size(); ++k) {
            const auto& b = panel.buttons[k];
            bs.push_back(Button{.look = l, .text = b.label, .target = target::Act{Do::panel_button, static_cast<std::uint16_t>(k)},
                                .primary = b.primary, .grow = b.primary}.view(c));
        }
        std::vector<Node> under;
        while (bs.size() > 2) under.insert(under.begin(), std::move(bs.back())), bs.pop_back();
        std::vector<Node> rows;
        rows.push_back(h_list(std::move(bs), 6).build());
        if (!under.empty()) rows.push_back(h_list(std::move(under), 6).build());
        parts.push_back((v(node(Hairline{}.view(c)), v_list(std::move(rows), 6) | pad(8, 8))).build());
    }
    return (v_list(std::move(parts)) | width(pw - 1) | min_size(pw - 1, 0) | bg(face::bg_bar) |
            role(mayag::a11y::Role::list) | label(panel.title))
        .build();
}

} // namespace eemacs::gui
