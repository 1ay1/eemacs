#include <eemacs/gui/widgets/frame/sidebar/sidebar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

namespace eemacs::gui {

Node Sidebar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;

    // ── header: the project's name, its tools, the branch ───────────────
    std::vector<Node> tools;
    if (l.plain)
        tools.push_back(IconButton{.icon = Icon::folder_open, .glyph = 12, .box = {20, 20}, .ink = face::fg_faint,
                                   .target = target::Act{Do::open_folder, 0}, .tip = "Open Folder", .keys = "Ctrl+K, Ctrl+O"}.view(c));
    tools.push_back(IconButton{.icon = Icon::search, .glyph = 12, .box = {20, 20}, .ink = face::fg_faint,
                               .target = target::SidebarFilter{},
                               .tip = l.plain ? "Filter files by name" : "Filter files (C-x p /)"}.view(c));
    if (branch)
        tools.push_back((h(node(IconText{.look = l, .icon = Icon::git_branch, .text = *branch, .ink = face::fg_faint, .glyph = 12}.view(c))) |
                         shrink() | min_size(0, 0) | pointer_cursor | opacity(0.85f) | hovered(opacity(1.0f)) | on(Target{target::Act{Do::branch, 0}}) |
                         tooltip(l.plain ? "Branch \u2014 click to switch, or start a new one" : "vc-mode: current branch"))
                            .build());

    std::vector<Node> parts;
    parts.push_back(PanelHeader{.look = l, .title = title}.view(c, std::move(tools)));

    // ── the filter line: a field with the query and a count ─────────────
    if (filter)
        parts.push_back((h(node(TextField{.look = l, .text = filter->query,
                                          .placeholder = l.plain ? "Type a file name" : "Filter", .focused = filter->typing,
                                          .count = filter->count, .target = target::SidebarFilter{1}, .label = "filter"}.view(c))) |
                         pad(0, 8, 4, 8))
                            .build());

    // ── the tree ────────────────────────────────────────────────────────
    std::vector<Node> list;
    for (std::size_t i = 0; i < rows.size(); ++i)
        list.push_back(TreeRow{.look = l, .index = static_cast<std::uint16_t>(i), .row = rows[i],
                               .lit = cursor == static_cast<int>(i)}.view(c));
    auto body = v_list(std::move(list), 1) | pad(2, 6, 10, 6);
    parts.push_back(scroll ? (v(std::move(body)) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() |
                              min_size(0, 0) | clip | on(target::SidebarGround{}))
                                 .build()
                           : (v(std::move(body)) | grow() | min_size(0, 0) | clip | on(target::SidebarGround{})).build());

    const float pw = look.sidebar_w > 0 ? look.sidebar_w : kWidth;
    // its inner edge is the Frame's (a Resizer: the panel is sized by dragging it)
    return (v_list(std::move(parts)) | width(pw - 1) | min_size(pw - 1, 0) | bg(face::bg_bar) |
            role(mayag::a11y::Role::list) | label("project"))
        .build();
}

} // namespace eemacs::gui
