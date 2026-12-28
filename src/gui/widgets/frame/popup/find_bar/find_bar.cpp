#include <eemacs/gui/widgets/frame/popup/find_bar/find_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/button/button.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>
#include <eemacs/gui/widgets/controls/toggle_chip/toggle_chip.hpp>

namespace eemacs::gui {

Node FindBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    constexpr float field_w = 340, field_h = 28;

    // a click in a field puts the typing there (10: what is searched for, 11: what replaces it);
    // `after`: what is at its right end, inside it
    const auto field = [&](const std::string& text, std::string_view placeholder, bool active, bool bad, std::uint8_t step,
                           std::vector<Node> after = {}) {
        std::vector<Node> cells;
        cells.push_back(InputLine{.look = l, .text = text, .placeholder = std::string(placeholder), .cursor = active ? cursor : 0, .mark = active ? mark : -1,
                                  .focused = active, .height = field_h - 4, .ink = bad ? face::fg_error : face::fg_default}.view(c));
        const bool more = !after.empty();
        for (Node& a : after) cells.push_back(std::move(a));
        auto f = h_list(std::move(cells), 8) | width(field_w) | height(field_h) | pad(0, more ? 3.0f : 9.0f, 0, 9) | align(mayag::Align::center) |
                 radius(corner(7)) | bg(face::fade(face::fg_default, 0.05f)) |
                 border(1, active ? (bad ? face::fg_error : face::fg_accent) : face::fade(face::fg_default, 0.12f)) | transition() |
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
        return IconButton{.icon = i, .box = {24, 24}, .ink = face::soft, .target = target::FindStep{step}, .tip = std::string(tip),
                          .keys = std::string(keys), .named = false}.view(c);
    };
    const auto word = [&](std::string_view say, std::string_view keys, std::uint8_t step) {
        return Button{.look = l, .text = std::string(say), .target = target::FindStep{step}, .height = field_h - 2, .tip = std::string(say),
                      .keys = std::string(keys)}.view(c);
    };
    const auto toggle = [&](std::string_view face_, bool on_, std::string_view tip, std::string_view keys, std::uint8_t step) {
        return ToggleChip{.look = l, .face = std::string(face_), .on = on_, .target = target::FindStep{step},
                          .tip = std::string(tip), .keys = std::string(keys)}.view(c);
    };
    // in the field: how many there are, then how it is searched for
    std::vector<Node> inside;
    if (!count.empty()) inside.push_back((text_owned(count) | font(l.ui_small) | fg(none ? face::fg_error : face::hush)).build());
    if (!asking) {
        std::vector<Node> how;
        how.push_back(toggle("Aa", match_case, "Match case", "Alt+C", 6));
        if (!plain_text) {
            how.push_back(toggle("W", whole_word, "Whole words", "Alt+W", 7));
            how.push_back(toggle(".*", regexp, "Regular expression", "Alt+R", 8));
        }
        inside.push_back((h_list(std::move(how), 1) | align(mayag::Align::center)).build());
    }
    // at the left: the arrow that shows and hides the row that replaces (a
    // terminal's output, and a replace that asks, have none: the looking glass)
    Node lead = plain_text || asking ? (h(node(icon(c, Icon::search, 14, Rgb_(face::soft)))) | size(24, 24) | center).build()
                                     : button(replace ? Icon::chevron_down : Icon::chevron_right,
                                              replace ? "Hide Replace" : "Replace", "Ctrl+H", 12);
    std::vector<Node> steps;
    steps.push_back(button(Icon::chevron_up, "Previous match", "Shift+Enter", 0));
    steps.push_back(button(Icon::chevron_down, "Next match", "Enter", 1));
    if (!asking && !plain_text) steps.push_back(button(Icon::list_tree, "Select every match", "Alt+Enter", 9));
    std::vector<Node> rows;
    rows.push_back((h(node(std::move(lead)),
                      node(field(query, "Find", !replace_active, none && !query.empty(), replace && !asking ? 10 : 0, std::move(inside))),
                      h_list(std::move(steps), 2),
                      spacer(),
                      node(button(Icon::close, "Close", "Esc", 2)))
                    | gap(6) | align(mayag::Align::center))
                       .build());
    if (replace && asking)
        rows.push_back((h(box() | size(24, 1), node(field(*replace, "Replace", replace_active, false, 0)),
                          h(node(word("Replace", "Enter", 3)), node(word("Skip", "Tab", 4)), node(word("All", "A", 5))) | gap(4))
                        | gap(6) | align(mayag::Align::center))
                           .build());
    else if (replace)
        rows.push_back((h(box() | size(24, 1), node(field(*replace, "Replace with", replace_active, false, 11)),
                          h(node(word("Replace", "Enter", 3)), node(word("Replace All", "Ctrl+Alt+Enter", 5))) | gap(4),
                          text_owned(std::string(in_selection ? "in the selected lines" : "")) | font(l.ui_small) | fg(face::hush))
                        | gap(6) | align(mayag::Align::center))
                           .build());
    return (h(node(Surface{.look = l, .pad = 8, .gap = 6, .radius = corner(11), .label = replace ? "find and replace" : "find",
                           .role = mayag::a11y::Role::dialog}.view(c, std::move(rows)))) |
            on(target::Minibuffer{}))
        .build();
}

} // namespace eemacs::gui
