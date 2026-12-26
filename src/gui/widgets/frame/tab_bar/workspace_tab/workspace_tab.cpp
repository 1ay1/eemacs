#include <eemacs/gui/widgets/frame/tab_bar/workspace_tab/workspace_tab.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

Node WorkspaceTab::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    Node close = IconButton{.icon = Icon::close, .glyph = 11, .box = {16, 16}, .target = target::TabClose{index},
                            .tip = "Close tab", .keys = l.plain ? "" : "C-x t 0", .rest = current ? 0.9f : 0.0f, .named = false}
                     .view(c);
    return (h(text_owned(std::to_string(index + 1)) | font(l.ui_small) | monospace | fg(current ? face::fg_accent : face::fg_faint),
              text_owned(name) | font(l.ui) | fg(current ? face::fg_default : face::fg_dim),
              node(std::move(close)))
            | gap(7) | pad(0, 6, 0, 10) | height(l.tab_h - 8) | align(mayag::Align::center) | radius(corner(7)) | group() |
            pointer_cursor | selected(current) | border(1, current ? face::line_border : face::fade(face::line_border, 0.0f)) |
            bg(current ? face::bg_window : face::fade(face::bg_window, 0.0f)) | hovered(bg(face::bg_hover)) | transition() |
            on(target::Tab{index}) | role(mayag::a11y::Role::tab) | label(name))
        .build();
}

} // namespace eemacs::gui
