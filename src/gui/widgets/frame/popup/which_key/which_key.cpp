#include <eemacs/gui/widgets/frame/popup/which_key/which_key.hpp>
#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

#include <algorithm>
#include <cmath>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node WhichKey::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    const float total_w = dock_w > 0 ? dock_w : c.size.x;

    float key_w = 0, desc_w = 0;
    for (const auto& b : bindings) {
        key_w = std::max(key_w, l.advance(c, b.key, l.ui_small, true) + 14);
        desc_w = std::max(desc_w, l.advance(c, b.description, l.ui) + (b.prefix ? 10 : 0));
    }
    desc_w = std::min(desc_w, 230.0f);
    const float cell_w = key_w + 22 + desc_w + 28;
    const int cols = std::max(1, static_cast<int>((total_w - 40) / cell_w));
    const int n = static_cast<int>(bindings.size());
    const int per_col = (n + cols - 1) / cols;

    std::vector<Node> columns;
    for (int col = 0; col < cols; ++col) {
        std::vector<Node> cells;
        for (int r = 0; r < per_col; ++r) {
            const int i = col * per_col + r;   // column-major, like which-key
            if (i >= n) break;
            const auto& b = bindings[static_cast<std::size_t>(i)];
            std::vector<Node> row;
            row.push_back(Kbd{.look = l, .keys = b.key, .strong = true, .ink = face::fg_accent, .min_w = key_w}.view(c));
            row.push_back((text<"\u2192"> | font(l.ui_small) | fg(face::hush)).build());
            row.push_back((text_owned(b.prefix ? "+" + b.description : b.description) | font(l.ui) |
                           fg(b.prefix ? face::fl_keyword : face::fg_default) | ellipsis | width(desc_w)).build());
            cells.push_back(ListRow{.look = l, .target = target::WhichKeyEntry{static_cast<std::uint16_t>(i)}, .height = l.sp(26),
                                    .gap = 8, .pad_l = 6, .pad_r = 6, .floats = true, .label = b.description,
                                    .role = mayag::a11y::Role::menu_item}.view(c, std::move(row)));
        }
        columns.push_back((v_list(std::move(cells), 2) | width(cell_w)).build());
    }

    return (v(h(node(Kbd{.look = l, .keys = prefix, .strong = true, .ink = face::fg_default}.view(c)),
                text_owned(std::to_string(n) + " bindings") | font(l.ui_small) | fg(face::hush),
                spacer(),
                text<"C-h  help    C-g  quit"> | font(l.ui_small) | monospace | fg(face::hush))
                  | gap(10) | align(mayag::Align::center),
              h_list(std::move(columns), 8))
            | gap(10) | pad(12, 16) | width(total_w) | radius(l.radius_lg, l.radius_lg, 0, 0) |
            bg(face::bg_popup) | border(1, face::line_strong) | elevation(mayag::var::depth(14)) |
            starting(opacity(0.0f), translate(0, 10)) | transition(mayag::var::motion_emphasis) |
            role(mayag::a11y::Role::menu) | label("which-key"))
        .build();
}

} // namespace eemacs::gui
