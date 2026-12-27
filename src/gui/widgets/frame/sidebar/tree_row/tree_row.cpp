#include <eemacs/gui/widgets/frame/sidebar/tree_row/tree_row.hpp>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/widgets/controls/matched_text/matched_text.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

namespace eemacs::gui {

Node TreeRow::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const Row& r = row;
    const char git = l.tree_git ? r.git : 0;
    // what git says of it, in the colours every editor uses: new is green,
    // changed amber, gone or in conflict red
    const auto status = git == 'A' || git == '?' ? face::fg_success : git == 'M' || git == 'R' ? face::fg_warning
                      : git == 'D' || git == 'U' ? face::fg_error : face::fg_dim;
    std::vector<Node> cells;
    if (r.depth > 0) {
        // a hairline down from each folder it is inside (under that folder's
        // arrow), running on through the gap to the next row
        std::vector<Node> guides;
        for (int j = 0; j < r.depth; ++j)
            guides.push_back((box() | size(1, l.tree_row + 1) | bg(face::line_border) |
                              absolute(j == 0 ? 6.0f : l.tree_indent * static_cast<float>(j) + l.gap + 6.0f, 0)).build());
        cells.push_back((z(std::move(guides)) | size(l.tree_indent * static_cast<float>(r.depth), l.tree_row)).build());
    }
    if (r.dir) {
        cells.push_back((h(node(icon(c, r.open ? Icon::chevron_down : Icon::chevron_right, 11, Rgb_(face::fg_faint)))) |
                         size(12, 12) | center).build());
        if (l.tree_icons) cells.push_back(icon(c, r.open ? Icon::folder_open : Icon::folder, 14, Rgb_(git ? status : r.ignored ? face::fg_faint : face::fg_dim)));
    } else {
        cells.push_back((box() | size(12, 1)).build());
        if (l.tree_icons) cells.push_back(r.ignored ? (h(node(file_icon(c.theme, r.name, 13).build())) | opacity(0.55f)).build()
                                                    : file_icon(c.theme, r.name, 13).build());
    }
    const auto name_fg = r.current ? face::fg_default : git ? status : r.ignored ? face::fg_faint : face::fg_dim;
    if (r.matches.empty())
        cells.push_back((text_owned(r.name) | font(l.ui) | fg(name_fg) | ellipsis | shrink() | min_size(0, 0)).build());
    else   // the filter's letters, lit
        cells.push_back((h(node(MatchedText{.text = r.name, .matches = &r.matches, .size = l.ui, .base = name_fg, .hit = face::fg_accent}.view(c))) | shrink() | min_size(0, 0) | clip).build());
    cells.push_back(spacer().build());
    if (r.modified) cells.push_back(Dot{.ink = face::fg_warning, .size = 6}.view(c));
    if (git && !r.dir)
        cells.push_back(Badge{.look = l, .text = git == '?' ? "A" : git == 'U' ? "!" : std::string(1, git), .ink = status,
                              .tip = git == 'A' ? "Added (new, and staged)" : git == '?' ? "New file (not in git yet)"
                                   : git == 'D' ? "Deleted" : git == 'R' ? "Renamed" : git == 'U' ? "In conflict: both sides changed it"
                                   : "Modified since the last commit"}.view(c));
    return ListRow{.look = l, .target = target::SidebarRow{index}, .height = l.tree_row, .gap = l.gap, .pad_l = l.pad - 2,
                   .pad_r = l.pad, .selected = r.current, .lit = lit && !r.current, .ring = r.marked, .label = r.name}
        .view(c, std::move(cells));
}

} // namespace eemacs::gui
