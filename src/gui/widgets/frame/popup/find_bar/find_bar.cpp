#include <eemacs/gui/widgets/frame/popup/find_bar/find_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>
#include <eemacs/gui/widgets/controls/toggle_chip/toggle_chip.hpp>

namespace eemacs::gui {

Node FindBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    constexpr float field_w = 260;

    // a click in a field puts the typing there (10: what is searched for, 11: what replaces it)
    const auto field = [&](const std::string& text, std::string_view placeholder, bool active, bool bad, std::uint8_t step) {
        auto f = h(node(InputLine{.look = l, .text = text, .placeholder = std::string(placeholder), .cursor = active ? cursor : 0, .mark = active ? mark : -1,
                                  .focused = active, .height = 22, .ink = bad ? face::fg_error : face::fg_default}.view(c))) |
                 width(field_w) | height(22) | pad(0, 8) | radius(corner(5)) | bg(face::fade(face::fg_default, 0.05f)) |
                 border(1, active ? (bad ? face::fg_error : face::fg_accent) : face::line_border) | transition() |
                 mayag::dsl::cursor(mayag::CursorShape::text);
        return step ? (std::move(f) | on(target::FindStep{step})).build() : std::move(f).build();
    };

    // the count arrives once isearch's lazy count has run (after a short idle);
    // until then a successful search shows nothing rather than "No results"
    std::string count;
    const bool none = failing && note.empty();   // (after a Replace All there is nothing left: that is no failure)
    if (!query.empty()) {
        if (!note.empty()) count = note;
        else if (failing) count = "No results";
        else if (asking && total > 0) count = std::to_string(total) + (total == 1 ? " match" : " matches");
        else if (total > 0 && current > 0) count = std::to_string(current) + " of " + std::to_string(total);
        else if (total > 0) count = std::to_string(total) + (total == 1 ? " match" : " matches");
    }

    const auto button = [&](Icon i, std::string_view tip, std::string_view keys, std::uint8_t step) {
        return IconButton{.icon = i, .box = {22, 22}, .target = target::FindStep{step}, .tip = std::string(tip),
                          .keys = std::string(keys), .named = false}.view(c);
    };
    const auto word = [&](std::string_view say, std::string_view keys, std::uint8_t step) {
        return Chip{.look = l, .target = target::FindStep{step}, .tip = std::string(say), .keys = std::string(keys), .height = 22}
            .view(c, (text_owned(std::string(say)) | font(l.ui_small) | fg(face::fg_default)).build());
    };
    const auto toggle = [&](std::string_view face_, bool on_, std::string_view tip, std::string_view keys, std::uint8_t step) {
        return ToggleChip{.look = l, .face = std::string(face_), .on = on_, .target = target::FindStep{step},
                          .tip = std::string(tip), .keys = std::string(keys)}.view(c);
    };
    Node toggles = asking ? box().build()
                   : plain_text ? (h(node(toggle("Aa", match_case, "Match case", "Alt+C", 6))) | align(mayag::Align::center)).build()
                           : (h(node(toggle("Aa", match_case, "Match case", "Alt+C", 6)), node(toggle("W", whole_word, "Whole words", "Alt+W", 7)),
                                node(toggle(".*", regexp, "Regular expression", "Alt+R", 8)),
                                node(button(Icon::list_tree, "Select every match", "Alt+Enter", 9)))
                              | gap(1) | align(mayag::Align::center)).build();
    // at the left: the arrow that shows and hides the row that replaces (a
    // terminal's output, and a replace that asks, have none: the looking glass)
    Node lead = plain_text || asking ? (h(node(icon(c, Icon::search, 14, Rgb_(face::fg_dim)))) | size(22, 22) | center).build()
                                     : button(replace ? Icon::chevron_down : Icon::chevron_right,
                                              replace ? "Hide Replace" : "Replace", "Ctrl+H", 12);
    std::vector<Node> rows;
    rows.push_back((h(node(std::move(lead)),
                      node(field(query, "Find", !replace_active, none && !query.empty(), replace && !asking ? 10 : 0)),
                      text_owned(count) | font(l.ui_small) | fg(none ? face::fg_error : face::fg_faint) | width(70),
                      node(std::move(toggles)),
                      h(node(button(Icon::chevron_up, "Previous match", "Shift+Enter", 0)),
                        node(button(Icon::chevron_down, "Next match", "Enter", 1)),
                        node(button(Icon::close, "Close", "Esc", 2))) | gap(2))
                    | gap(6) | align(mayag::Align::center))
                       .build());
    if (replace && asking)
        rows.push_back((h(box() | size(22, 1), node(field(*replace, "Replace", replace_active, false, 0)),
                          h(node(word("Replace", "Enter", 3)), node(word("Skip", "Tab", 4)), node(word("All", "A", 5))) | gap(4))
                        | gap(6) | align(mayag::Align::center))
                           .build());
    else if (replace)
        rows.push_back((h(box() | size(22, 1), node(field(*replace, "Replace with", replace_active, false, 11)),
                          h(node(word("Replace", "Enter", 3)), node(word("Replace All", "Ctrl+Alt+Enter", 5))) | gap(4),
                          text_owned(std::string(in_selection ? "in the selected lines" : "")) | font(l.ui_small) | fg(face::fg_faint))
                        | gap(6) | align(mayag::Align::center))
                           .build());
    return (h(node(Surface{.look = l, .pad = 9, .gap = 6, .radius = corner(8), .label = replace ? "find and replace" : "find",
                           .role = mayag::a11y::Role::dialog}.view(c, std::move(rows)))) |
            on(target::Minibuffer{}))
        .build();
}

} // namespace eemacs::gui
