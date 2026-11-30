#include <eemacs/gui/frame/popup/transient/transient.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node Transient::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const float total_w = dock_w > 0 ? dock_w : c.size.x;

    std::vector<Node> cols;
    std::uint16_t idx = 0;
    for (const auto& g : groups) {
        std::vector<Node> rows;
        rows.push_back((text_owned(g.heading) | font(l.ui_small) | semibold | tracking(0.4f) | fg(face::fl_type) |
                        pad(0, 6, 4, 6)).build());
        for (const auto& s : g.suffixes) {
            const bool on_ = s.argument.value_or(false);
            std::vector<Node> cells;
            cells.push_back((h(text_owned(s.key) | font(l.ui_small) | monospace | semibold | fg(face::fg_accent)) |
                             sheet::kbd | min_size(30, 0) | center).build());
            cells.push_back((text_owned(s.description) | font(l.ui) |
                             fg(!s.argument || on_ ? face::fg_default : face::fg_dim)).build());
            if (s.argument)
                cells.push_back((h(text_owned(s.flag) | font(l.ui_small) | monospace |
                                   fg(on_ ? face::fg_accent : face::fg_faint))
                                 | pad(1, 6) | radius(corner(4)) | bg(on_ ? face::fade(face::fg_accent, 0.14f)
                                                                  : face::fade(face::fg_default, 0.0f)))
                                    .build());
            rows.push_back((h_list(std::move(cells), 9) | height(26) | pad(0, 6) | align(mayag::Align::center) |
                            sheet::row | on(target::TransientSuffix{idx++}) |
                            role(s.argument ? mayag::a11y::Role::checkbox : mayag::a11y::Role::menu_item) |
                            label(s.description))
                               .build());
        }
        cols.push_back((v_list(std::move(rows), 2) | min_size(170, 0)).build());
    }

    return (v(h(node(icon(c, Icon::git_commit, 15, Rgb_(face::fg_accent))),
                text_owned(title) | font(l.ui + 1) | semibold | fg(face::fg_default),
                spacer(),
                h(text<"C-g"> | font(l.ui_small) | monospace | fg(face::fg_dim)) | sheet::kbd,
                text<"quit"> | font(l.ui_small) | fg(face::fg_faint),
                h(text<"C-t"> | font(l.ui_small) | monospace | fg(face::fg_dim)) | sheet::kbd,
                text<"common commands"> | font(l.ui_small) | fg(face::fg_faint))
                  | gap(8) | align(mayag::Align::center),
              h_list(std::move(cols), 28))
            | gap(12) | pad(12, 16) | width(total_w) | radius(l.radius_lg, l.radius_lg, 0, 0) |
            bg(face::bg_popup) | border(1, face::line_strong) | elevation(mayag::var::depth(14)) |
            starting(opacity(0.0f), translate(0, 10)) | transition(mayag::var::motion_emphasis) |
            role(mayag::a11y::Role::dialog) | label(title))
        .build();
}

} // namespace eemacs::gui
