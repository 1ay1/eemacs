#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

#include <algorithm>
#include <cmath>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/text.hpp>
#include <eemacs/gui/widgets/controls/input_caret/input_caret.hpp>

namespace eemacs::gui {

Node InputLine::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const float fs = size > 0 ? size : l.ui;
    const float hgt = height > 0 ? height : std::round(fs * 1.7f);
    const float caret_h = std::round(fs * 1.25f);
    const std::size_t at = cursor < 0 ? text.size() : byte_of_col(text, cursor);
    const float caret_x = l.advance(c, std::string_view(text).substr(0, at), fs);
    std::vector<Node> layers;
    if (mark >= 0) {   // what is selected, behind the text
        const float mark_x = l.advance(c, std::string_view(text).substr(0, byte_of_col(text, mark)), fs);
        layers.push_back((box() | mayag::dsl::size(std::abs(mark_x - caret_x), caret_h + 2) | radius(corner(3)) | bg(face::region) |
                          absolute(std::min(mark_x, caret_x), (hgt - caret_h - 2) * 0.5f))
                             .build());
    }
    Node typed = text.empty() ? (text_owned(placeholder) | font(fs) | fg(face::hush) | ellipsis).build()
                              : (text_owned(text) | font(fs) | fg(ink) | ellipsis).build();
    layers.push_back((h(node(std::move(typed))) | mayag::dsl::height(hgt) | align(mayag::Align::center)).build());
    if (focused) {   // (in an empty field it is on the hint's first letter)
        const std::string& on = text.empty() ? placeholder : text;
        layers.push_back(InputCaret{.look = l, .at = {caret_x, (hgt - caret_h) * 0.5f}, .height = caret_h,
                                    .under = at < on.size() ? on.substr(at, mayag::typo::seg::next_grapheme(on, at) - at) : std::string(), .size = fs}.view(c));
    }
    return (z(std::move(layers)) | grow() | min_size(0, 0) | mayag::dsl::height(hgt)).build();
}

Node TextField::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const float hgt = height > 0 ? height : l.control_h;
    const float fs = size > 0 ? size : l.ui;
    std::vector<Node> cells;
    if (icon) cells.push_back(mayag::dsl::icon(c, *icon, std::round(fs * 0.95f), Rgb_(focused ? face::fg_accent : face::fg_faint)));
    cells.push_back(InputLine{.look = l, .text = text, .placeholder = placeholder, .focused = focused, .size = fs,
                              .height = hgt - 4}.view(c));
    if (!count.empty()) cells.push_back((text_owned(count) | font(l.ui_small) | fg(face::fg_faint)).build());
    const std::string& said = label.empty() ? placeholder : label;
    auto f = h_list(std::move(cells), l.gap + 2) | mayag::dsl::height(hgt) | pad(0, l.pad) | align(mayag::Align::center) |
             sheet::field | mayag::dsl::radius(corner(radius)) | selected(focused) | text_cursor |
             when(width > 0, mayag::dsl::width(width)) | when(width <= 0, grow()) |
             role(mayag::a11y::Role::text_field) | mayag::dsl::label(said);
    return target ? (std::move(f) | on(*target)).build() : std::move(f).build();
}

} // namespace eemacs::gui
