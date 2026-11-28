#include <eemacs/gui/frame/popup/tooltip/tooltip.hpp>

#include <eemacs/gui/core/sheet.hpp>

namespace eemacs::gui {

Node Tooltip::view(const Ctx&) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    std::vector<Node> rows;
    if (title)
        rows.push_back((text_owned(*title) | font(l.code - 1) | monospace | semibold | fg(face::fl_function) |
                        wrap_text).build());
    if (title && !body.empty())
        rows.push_back((box() | height(1) | width(pct(100)) | bg(face::line_border)).build());
    for (const auto& b : body)
        rows.push_back((text_owned(b) | font(l.ui) | fg(face::fg_dim) | wrap_text | line_height(1.4f)).build());
    return (v_list(std::move(rows), 6) | pad(8, 11) | max_size(max_width, 400) | radius(l.radius) | sheet::popup |
            role(mayag::a11y::Role::dialog) | label(title.value_or("tooltip")))
        .build();
}

} // namespace eemacs::gui
