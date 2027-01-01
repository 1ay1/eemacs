#include <eemacs/gui/widgets/frame/sidebar/panel_row/panel_row.hpp>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/checkbox/checkbox.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

namespace eemacs::gui {

Node PanelRow::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const Row& r = row;
    const bool head = r.kind == Row::Kind::header;
    const auto status = r.letter == 'A' ? face::fg_success : r.letter == 'D' || r.letter == 'U' ? face::fg_error : face::fg_warning;
    std::vector<Node> cells;
    if (r.depth > 0 && r.kind == Row::Kind::item)
        cells.push_back(TreeGuides{.depth = r.depth, .indent = l.tree_indent, .row_h = l.tree_row, .gap = l.gap, .at = 8}.view(c));
    else if (r.depth > 0) cells.push_back((box() | size(l.tree_indent * static_cast<float>(r.depth), 1)).build());
    if (r.check >= 0)
        cells.push_back(Checkbox{.state = r.check == 1 ? Checkbox::State::ticked : r.check == 2 ? Checkbox::State::partly
                                                                                                : Checkbox::State::empty,
                                 .target = target::Act{Do::panel_check, index},
                                 .tip = r.check == 1 ? "Leave out of the commit" : "Add to the commit"}.view(c));
    if (r.kind == Row::Kind::file && l.tree_icons) cells.push_back(file_icon(c.theme, r.label, 13).build());
    const bool value = r.kind == Row::Kind::leaf || r.kind == Row::Kind::open || r.kind == Row::Kind::closed;
    if (value)
        cells.push_back(r.kind == Row::Kind::leaf ? (box() | size(10, 1)).build()
                                                  : icon(c, r.kind == Row::Kind::open ? Icon::chevron_down : Icon::chevron_right, 10,
                                                         Rgb_(face::fg_dim)));
    bool kind_said = false;   // a definition: its kind is a tile (the word beside it would say it twice)
    if (r.kind == Row::Kind::item && !r.detail.empty()) cells.push_back(symbol_badge(l, r.detail, &kind_said).view(c));
    const auto ink = r.current || value || r.kind == Row::Kind::item ? face::fg_default : r.letter ? status : face::fg_dim;
    cells.push_back(head ? (text_owned(r.label) | font(l.ui_small) | semibold | fg(ink)).build()
                         : (text_owned(r.label) | font(l.ui) | when(r.current && r.kind == Row::Kind::item, semibold) | fg(ink) | ellipsis |
                            shrink() | min_size(0, 0)).build());
    if (!r.detail.empty() && !kind_said)
        cells.push_back((text_owned(r.detail) | font(l.ui_small) | fg(value ? face::fg_dim : face::fg_faint) | ellipsis | shrink() |
                         min_size(0, 0)).build());
    cells.push_back(spacer().build());
    if (r.letter)
        cells.push_back(Badge{.look = l, .text = std::string(1, r.letter), .ink = status,
                              .tip = r.letter == 'A' ? "New file" : r.letter == 'D' ? "Deleted" : r.letter == 'R' ? "Renamed"
                                     : r.letter == 'U' ? "Conflict to resolve" : "Modified"}.view(c));
    return ListRow{.look = l, .target = target::Act{Do::panel_row, index}, .height = head ? l.tree_row + 4 : l.tree_row,
                   .gap = l.gap, .pad_l = r.check >= 0 ? 4.0f : l.pad - 2, .pad_r = l.pad, .width = width,
                   .selected = r.current, .label = r.label}
        .view(c, std::move(cells));
}

} // namespace eemacs::gui
