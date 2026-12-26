#include <eemacs/gui/widgets/frame/tab_bar/tab_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/frame/tab_bar/workspace_tab/workspace_tab.hpp>

namespace eemacs::gui {

Node TabBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    std::vector<Node> kids;
    for (std::size_t k = 0; k < tabs.size(); ++k)
        kids.push_back(WorkspaceTab{.look = l, .index = static_cast<std::uint8_t>(k), .name = tabs[k],
                                    .current = static_cast<int>(k) == current}.view(c));
    kids.push_back(IconButton{.icon = Icon::plus, .glyph = 13, .target = target::TabNew{}, .tip = "New tab",
                              .keys = l.plain ? "" : "C-x t 2", .named = false}.view(c));
    return (h(h_list(std::move(kids), 4) | align(mayag::Align::center), spacer())
            | height(l.tab_h) | width(pct(100)) | pad(0, 8) | align(mayag::Align::center) | bg(face::bg_frame) |
            role(mayag::a11y::Role::list) | label("tabs"))
        .build();
}

} // namespace eemacs::gui
