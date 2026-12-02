#include <eemacs/gui/frame/popup/find_bar/find_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>

namespace eemacs::gui {

Node FindBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    constexpr float field_w = 260;

    const auto field = [&](const std::string& text, std::string_view placeholder, bool active, bool bad) {
        const std::size_t at = byte_of_col(text, active ? cursor : 0);
        const float caret_x = l.advance(c, std::string_view(text).substr(0, at), l.ui);
        Node shown = text.empty()
            ? (text_owned(std::string(placeholder)) | font(l.ui) | fg(face::fg_faint)).build()
            : (text_owned(text) | font(l.ui) | fg(bad ? face::fg_error : face::fg_default) | ellipsis).build();
        std::vector<Node> layers;
        layers.push_back((h(node(std::move(shown))) | height(22) | align(mayag::Align::center)).build());
        if (active)
            layers.push_back((box() | size(2, 16) | radius(corner(1)) | bg(face::cursor) | absolute(caret_x, 3)).build());
        return (z(std::move(layers)) | width(field_w) | height(22) | pad(0, 8) | radius(corner(5)) |
                bg(face::fade(face::fg_default, 0.05f)) |
                border(1, active ? (bad ? face::fg_error : face::fg_accent) : face::line_border))
            .build();
    };

    // the count arrives once isearch's lazy count has run (after a short idle);
    // until then a successful search shows nothing rather than "No results"
    std::string count;
    if (!query.empty()) {
        if (failing) count = "No results";
        else if (total > 0) count = std::to_string(current) + " of " + std::to_string(total);
    }

    std::vector<Node> rows;
    rows.push_back((h(node(icon(c, Icon::search, 14, Rgb_(face::fg_dim))),
                      node(field(query, "Find", !replace_active, failing && !query.empty())),
                      text_owned(count) | font(l.ui_small) | fg(failing ? face::fg_error : face::fg_faint) | width(70))
                    | gap(8) | align(mayag::Align::center))
                       .build());
    if (replace)
        rows.push_back((h(box() | size(14, 1), node(field(*replace, "Replace", replace_active, false)),
                          text<"y / n / !"> | font(l.ui_small) | fg(face::fg_faint) | width(70))
                        | gap(8) | align(mayag::Align::center))
                           .build());
    return (v_list(std::move(rows), 6) | pad(8, 10) | radius(corner(8)) | sheet::popup | on(target::Minibuffer{}) |
            role(mayag::a11y::Role::dialog) | label(replace ? "find and replace" : "find"))
        .build();
}

} // namespace eemacs::gui
