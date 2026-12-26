#include <eemacs/gui/widgets/frame/window_tree/window/page/recent_row/recent_row.hpp>

#include <mayag/widget/file_icon.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node RecentRow::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    return (h(node(file_icon(c.theme, file.name, 13).build()),
              text_owned(file.name) | font(l.ui) | fg(face::fg_default),
              text_owned(file.where) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | shrink(),
              spacer())
            | gap(10) | height(30) | pad(0, 10) | mayag::dsl::width(width) | align(mayag::Align::center) |
            sheet::row | on(target::PageRecent{window, index}) |
            role(mayag::a11y::Role::button) | label(file.name))
        .build();
}

} // namespace eemacs::gui
