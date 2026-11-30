#include <eemacs/gui/frame/popup/which_key/which_key.hpp>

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
            cells.push_back((h(h(text_owned(b.key) | font(l.ui_small) | monospace | semibold | fg(face::fg_accent)) |
                                   sheet::kbd | min_size(key_w, 0) | center,
                               text<"\u2192"> | font(l.ui_small) | fg(face::fg_faint),
                               text_owned(b.prefix ? "+" + b.description : b.description) | font(l.ui) |
                                   fg(b.prefix ? face::fl_keyword : face::fg_default) | ellipsis | width(desc_w))
                             | gap(8) | height(26) | pad(0, 6) | align(mayag::Align::center) | sheet::row |
                             on(target::WhichKeyEntry{static_cast<std::uint16_t>(i)}) |
                             role(mayag::a11y::Role::menu_item) | label(b.description))
                                .build());
        }
        columns.push_back((v_list(std::move(cells), 2) | width(cell_w)).build());
    }

    return (v(h(h(text_owned(prefix) | font(l.ui_small) | monospace | semibold | fg(face::fg_default)) | sheet::kbd,
                text_owned(std::to_string(n) + " bindings") | font(l.ui_small) | fg(face::fg_faint),
                spacer(),
                text<"C-h  help    C-g  quit"> | font(l.ui_small) | monospace | fg(face::fg_faint))
                  | gap(10) | align(mayag::Align::center),
              h_list(std::move(columns), 8))
            | gap(10) | pad(12, 16) | width(total_w) | radius(l.radius_lg, l.radius_lg, 0, 0) |
            bg(face::bg_popup) | border(1, face::line_strong) | elevation(mayag::var::depth(14)) |
            starting(opacity(0.0f), translate(0, 10)) | transition(mayag::var::motion_emphasis) |
            role(mayag::a11y::Role::menu) | label("which-key"))
        .build();
}

} // namespace eemacs::gui
