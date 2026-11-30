#include <eemacs/gui/frame/sidebar/sidebar.hpp>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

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
    if (branch)
        head.push_back((h(node(icon(c, Icon::git_branch, 12, Rgb_(face::fg_faint))),
                          text_owned(*branch) | font(l.ui_small) | fg(face::fg_faint))
                        | gap(5) | align(mayag::Align::center) |
                        tooltip(l.plain ? "Current branch" : "vc-mode: current branch"))
                           .build());
    Node header = (h_list(std::move(head)) | height(l.tab_h) | pad(0, 12, 0, 14) | align(mayag::Align::center))
                      .build();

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
        cells.push_back((text_owned(r.name) | font(l.ui) |
                         fg(r.current ? face::fg_default : r.git ? status : face::fg_dim) | ellipsis | shrink() |
                         min_size(0, 0))
                            .build());
        cells.push_back(spacer().build());
        if (r.modified)
            cells.push_back((box() | size(6, 6) | radius(3) | bg(face::fg_warning)).build());
        if (r.git && !r.dir)
            cells.push_back((text_owned(std::string(1, r.git)) | font(l.ui_small) | semibold | fg(status) |
                             tooltip(r.git == 'A' ? "Added (new file)" : "Modified since the last commit"))
                                .build());
        auto row = h_list(std::move(cells), 6) | height(kRow) | pad(0, 10, 0, 8) | align(mayag::Align::center) |
                   radius(6) | sheet::row | on(target::SidebarRow{static_cast<std::uint16_t>(i)}) |
                   role(mayag::a11y::Role::list_item) | label(r.name);
        // the row a context menu belongs to keeps an accent ring while it's open
        const auto ring = [&](auto&& rw) {
            return r.marked ? (std::forward<decltype(rw)>(rw) | border(1, face::fade(face::fg_accent, 0.75f))).build()
                            : std::forward<decltype(rw)>(rw).build();
        };
        list.push_back(r.current ? ring(std::move(row) | bg(face::bg_selected)) : ring(std::move(row)));
    }
    auto body = v_list(std::move(list), 1) | pad(2, 6, 10, 6);
    Node scroller = scroll ? (v(std::move(body)) | mayag::dsl::scroll(*scroll, mayag::ScrollAxis::vertical) | grow() |
                              min_size(0, 0) | clip)
                                 .build()
                           : (v(std::move(body)) | grow() | min_size(0, 0) | clip).build();

    Node panel = (v(node(std::move(header)), node(std::move(scroller))) | width(kWidth - 1) | min_size(kWidth - 1, 0) |
                  bg(face::bg_bar) | role(mayag::a11y::Role::list) | label("project"))
                     .build();
    return (h(node(std::move(panel)), box() | width(1) | bg(face::line_border)) | min_size(kWidth, 0)).build();
}

} // namespace eemacs::gui
