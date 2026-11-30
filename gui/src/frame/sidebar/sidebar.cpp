#include <eemacs/gui/frame/sidebar/sidebar.hpp>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/matched.hpp>
#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node Sidebar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    constexpr float kIndent = 12, kRow = 24;

    // ── header: project, branch ─────────────────────────────────────────
    std::vector<Node> head;
    head.push_back((text_owned(title) | font(l.ui_small - 0.5f) | semibold | tracking(0.8f) | fg(face::fg_dim))
                       .build());
    head.push_back(spacer().build());
    head.push_back((h(node(icon(c, Icon::search, 12, Rgb_(face::fg_faint)))) | size(20, 20) | center | radius(corner(5)) |
                    sheet::row | on(target::SidebarFilter{}) | role(mayag::a11y::Role::button) |
                    label(l.plain ? "Filter files" : "Filter the project panel") |
                    tooltip(l.plain ? "Filter files by name" : "Filter files (C-x p /)"))
                       .build());
    if (branch)
        head.push_back((h(node(icon(c, Icon::git_branch, 12, Rgb_(face::fg_faint))),
                          text_owned(*branch) | font(l.ui_small) | fg(face::fg_faint))
                        | gap(5) | align(mayag::Align::center) |
                        tooltip(l.plain ? "Current branch" : "vc-mode: current branch"))
                           .build());
    Node header = (h_list(std::move(head), 6) | height(l.tab_h) | pad(0, 12, 0, 14) | align(mayag::Align::center))
                      .build();

    // ── the filter line: a search field with the query and a count ──────
    std::optional<Node> filter_line;
    if (filter) {
        std::vector<Node> f;
        f.push_back(icon(c, Icon::search, 12, Rgb_(face::fg_accent)));
        f.push_back((text_owned(filter->query.empty() ? std::string(l.plain ? "Type a file name" : "Filter") : filter->query) |
                     font(l.ui) | fg(filter->query.empty() ? face::fg_faint : face::fg_default) | ellipsis | shrink() |
                     min_size(0, 0))
                        .build());
        if (filter->typing) f.push_back((box() | size(1.5f, 15) | bg(face::cursor)).build());
        f.push_back(spacer().build());
        if (!filter->count.empty())
            f.push_back((text_owned(filter->count) | font(l.ui_small) | fg(face::fg_faint)).build());
        Node field = (h_list(std::move(f), 6) | height(26) | pad(0, 10, 0, 10) | align(mayag::Align::center) |
                      radius(corner(6)) | bg(face::bg_selected) | border(1, face::fade(face::fg_accent, filter->typing ? 0.6f : 0.2f)) |
                      grow() | on(target::SidebarFilter{}) | role(mayag::a11y::Role::text_field) | label("filter"))
                         .build();
        filter_line = (h(node(std::move(field))) | pad(0, 8, 4, 8)).build();
    }

    // ── rows ────────────────────────────────────────────────────────────
    std::vector<Node> list;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        const auto status = r.git == 'A' ? face::fg_success : r.git == 'M' ? face::fg_warning : face::fg_dim;
        std::vector<Node> cells;
        if (r.depth > 0) cells.push_back((box() | size(kIndent * static_cast<float>(r.depth), 1)).build());
        if (r.dir) {
            cells.push_back((h(node(icon(c, r.open ? Icon::chevron_down : Icon::chevron_right, 11,
                                         Rgb_(face::fg_faint)))) | size(12, 12) | center).build());
            cells.push_back(icon(c, r.open ? Icon::folder_open : Icon::folder, 14,
                                 Rgb_(r.git ? status : face::fg_dim)));
        } else {
            cells.push_back((box() | size(12, 1)).build());
            cells.push_back(file_icon(c.theme, r.name, 13).build());
        }
        const auto name_fg = r.current ? face::fg_default : r.git ? status : face::fg_dim;
        if (r.matches.empty())
            cells.push_back((text_owned(r.name) | font(l.ui) | fg(name_fg) | ellipsis | shrink() | min_size(0, 0)).build());
        else   // the filter's letters, lit
            cells.push_back((h(node(matched_text(r.name, r.matches, l.ui, name_fg, face::fg_accent))) | shrink() | min_size(0, 0) | clip).build());
        cells.push_back(spacer().build());
        if (r.modified)
            cells.push_back((box() | size(6, 6) | radius(3) | bg(face::fg_warning)).build());
        if (r.git && !r.dir)
            cells.push_back((text_owned(std::string(1, r.git)) | font(l.ui_small) | semibold | fg(status) |
                             tooltip(r.git == 'A' ? "Added (new file)" : "Modified since the last commit"))
                                .build());
        auto row = h_list(std::move(cells), 6) | height(kRow) | pad(0, 10, 0, 8) | align(mayag::Align::center) |
                   radius(corner(6)) | sheet::row | on(target::SidebarRow{static_cast<std::uint16_t>(i)}) |
                   role(mayag::a11y::Role::list_item) | label(r.name);
        // the row a context menu belongs to keeps an accent ring while it's open
        const auto ring = [&](auto&& rw) {
            return r.marked ? (std::forward<decltype(rw)>(rw) | border(1, face::fade(face::fg_accent, 0.75f))).build()
                            : std::forward<decltype(rw)>(rw).build();
        };
        const bool lit = r.current || cursor == static_cast<int>(i);
        list.push_back(r.current ? ring(std::move(row) | bg(face::bg_selected))
                       : lit     ? ring(std::move(row) | bg(face::fade(face::fg_accent, 0.12f))) : ring(std::move(row)));
    }
    auto body = v_list(std::move(list), 1) | pad(2, 6, 10, 6);
    Node scroller = scroll ? (v(std::move(body)) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() |
                              min_size(0, 0) | clip)
                                 .build()
                           : (v(std::move(body)) | grow() | min_size(0, 0) | clip).build();

    std::vector<Node> parts;
    parts.push_back(std::move(header));
    if (filter_line) parts.push_back(std::move(*filter_line));
    parts.push_back(std::move(scroller));
    const float pw = look.sidebar_w > 0 ? look.sidebar_w : kWidth;
    Node panel = (v_list(std::move(parts)) | width(pw - 1) | min_size(pw - 1, 0) | bg(face::bg_bar) |
                  role(mayag::a11y::Role::list) | label("project"))
                     .build();
    return (h(node(std::move(panel)), box() | width(1) | bg(face::line_border)) | min_size(pw, 0)).build();
}

} // namespace eemacs::gui
