#include <eemacs/gui/widgets/frame/popup/completion_popup/popup_item/popup_item.hpp>

#include <eemacs/gui/widgets/controls/matched_text/matched_text.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>

namespace eemacs::gui {

namespace {

struct KindLook { std::string_view letter; mayag::var::Token tok; };

[[nodiscard]] KindLook look_of(CompletionKind k) noexcept {
    switch (k) {
        case CompletionKind::function: return {"f", face::fl_function};
        case CompletionKind::variable: return {"v", face::fl_property};
        case CompletionKind::type:     return {"T", face::fl_type};
        case CompletionKind::keyword:  return {"k", face::fl_keyword};
        case CompletionKind::snippet:  return {"s", face::fl_string};
        case CompletionKind::field:    return {"\u00B7", face::fl_constant};
        case CompletionKind::module:   return {"m", face::fl_preprocessor};
        case CompletionKind::text:     return {"t", face::fl_comment};
    }
    return {"?", face::fg_dim};
}

} // namespace

Node PopupItem::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const KindLook k = look_of(item.kind);
    std::vector<Node> cells;
    cells.push_back(Badge{.look = l, .text = std::string(k.letter), .ink = k.tok, .kind = Badge::Kind::tile}.view(c));
    // the name, then what it takes: quieter, and cut with an ellipsis when it is long
    // (`<` begins a template's parameters; `operator<` is a name)
    const std::size_t at = item.label.find_first_of("(<");
    const std::size_t paren = at != std::string::npos && (at == 0 || std::string_view(item.label).substr(0, at).ends_with("operator"))
                                  ? item.label.find('(') : at;
    const std::string_view name = std::string_view(item.label).substr(0, paren);
    std::vector<Node> said;
    said.push_back(MatchedText{.text = name, .matches = &item.matches, .size = l.code - 0.5f, .base = face::fg_default, .hit = face::fg_accent, .mono = true}.view(c));
    if (paren != std::string::npos)
        said.push_back((text_owned(item.label.substr(paren)) | font(l.code - 0.5f) | monospace | no_ligatures | fg(face::soft) |
                        ellipsis | shrink() | min_size(0, 0)).build());
    cells.push_back((h_list(std::move(said)) | width(label_w) | min_size(0, 0) | clip).build());
    if (note_w > 0) cells.push_back((text_owned(item.annotation) | font(l.ui_small) | fg(selected ? face::soft : face::hush) | ellipsis | width(note_w) |
                     text_align(mayag::TextAlign::right)).build());
    return ListRow{.look = l, .target = target::PopupItem{static_cast<std::uint16_t>(index)}, .height = kHeight, .gap = 8,
                   .pad_l = 5, .pad_r = 8, .selected = selected, .floats = true, .label = item.label}
        .view(c, std::move(cells));
}

} // namespace eemacs::gui
