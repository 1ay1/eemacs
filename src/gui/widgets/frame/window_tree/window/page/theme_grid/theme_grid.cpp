#include <eemacs/gui/widgets/frame/window_tree/window/page/theme_grid/theme_grid.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>
#include <eemacs/gui/widgets/controls/list_row/list_row.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

namespace eemacs::gui {

Node ThemeTile::view(const Ctx&) const {
    using namespace mayag::dsl;
    const Look& l = look;
    const EmacsTheme& t = *theme;
    constexpr float tw = kWidth, th = kHeight;
    const auto bar = [&](Rgb col_, float x, float y, float w) {
        return (box() | size(w, 4) | radius(corner(2)) | bg(col_) | absolute(x, y)).build();
    };
    // a window in its colours: the bar on top, a few lines of code, its accent
    Node preview = (z(box() | size(tw, th) | radius(corner(8)) | bg(t.bg_window),
                      box() | size(tw, 12) | radius(corner(8), corner(8), 0, 0) | bg(t.bg_bar) | absolute(0, 0),
                      node(bar(t.fl_keyword, 10, 20, 22)), node(bar(t.fl_function, 36, 20, 38)),
                      node(bar(t.fl_string, 18, 31, 46)), node(bar(t.fl_comment, 18, 42, 30)),
                      node(bar(t.fl_type, 10, 53, 26)), node(bar(t.fl_number, 40, 53, 14)),
                      box() | size(6, 6) | radius(3) | bg(t.fg_accent) | absolute(tw - 12, 3))
                    | size(tw, th))
                       .build();
    // the one in use wears the accent; the one being tried on a quieter ring
    const float line = chosen ? 2.0f : trying ? 1.5f : 1.0f;
    const auto ring = chosen ? face::fg_accent : trying ? face::fade(face::fg_accent, 0.6f) : face::line_border;
    return (v(h(node(std::move(preview))) | radius(corner(9)) | border(line, ring),
              text_owned(name) | font(l.ui_small - 0.5f) | fg(chosen || trying ? face::fg_default : face::fg_dim) | ellipsis | width(tw))
            | gap(6) | role(mayag::a11y::Role::button) | label(name))
        .build();
}

Node ThemeSwatch::view(const Ctx&) const {
    using namespace mayag::dsl;
    const EmacsTheme& t = *theme;
    const float w = width, hh = height;
    const auto dot = [&](Rgb col_, float x) {
        return (box() | size(5, 5) | radius(2.5f) | bg(col_) | absolute(x, (hh - 5) / 2)).build();
    };
    return (z(box() | size(w, hh) | radius(corner(4)) | bg(t.bg_window) | border(1, face::line_border),
              node(dot(t.fl_keyword, 5)), node(dot(t.fl_function, 12)), node(dot(t.fl_string, 19)), node(dot(t.fg_accent, 26)))
            | size(w, hh))
        .build();
}

Node ThemeButton::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const target::PageSetting at{window, index, ThemeGrid::kDropdown};
    auto button = h(node(ThemeSwatch{.theme = theme}.view(c)),
                    text_owned(name) | font(l.ui) | fg(face::fg_default) | ellipsis | width(150),
                    node(icon(c, open ? Icon::chevron_up : Icon::chevron_down, 12, Rgb_(face::fg_dim))))
                  | gap(8) | align(mayag::Align::center) | height(l.sp(32)) | pad(0, 10, 0, 7) | radius(corner(8)) |
                  bg(face::fade(face::fg_default, open ? 0.10f : 0.06f)) | border(1, open ? face::fade(face::fg_accent, 0.7f) : face::line_border) |
                  role(mayag::a11y::Role::button) | label("Theme: " + name);
    if (locked) return (std::move(button) | opacity(0.45f)).build();
    auto live = std::move(button) | pointer_cursor | hovered(bg(face::fade(face::fg_default, 0.10f))) | on(at);
    // (no tip while the list is open: it would sit on the list)
    return open ? std::move(live).build() : (std::move(live) | tooltip("Every theme, to search and to try on")).build();
}

Node ThemeMenu::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const auto at = [&](int opt) { return target::PageSetting{window, index, static_cast<std::uint16_t>(opt)}; };
    const float inner = kWidth - 12;
    std::vector<Node> body;

    // the search box (the keys are its), and which are wanted
    std::string said = matches == total ? std::to_string(total) + " themes"
                       : std::to_string(matches) + " of " + std::to_string(total);
    body.push_back(TextField{.look = l, .text = query, .placeholder = "Search themes", .focused = true, .count = std::move(said),
                             .target = Target{at(ThemeGrid::kSearch)}, .height = l.sp(32), .width = inner, .radius = 7,
                             .label = "Search themes"}.view(c));
    {
        const auto chip = [&](std::string_view word, int md, std::uint16_t opt) {
            const bool on_ = mode == md;
            return (h(text_owned(std::string(word)) | font(l.ui_small + 0.5f) | when(on_, semibold) | fg(on_ ? face::fg_default : face::fg_dim))
                    | height(l.sp(26)) | pad(0, 12) | align(mayag::Align::center) | radius(corner(6)) |
                    bg(on_ ? face::fade(face::fg_accent, 0.20f) : face::fade(face::fg_default, 0.0f)) |
                    hovered(bg(on_ ? face::fade(face::fg_accent, 0.20f) : face::fade(face::fg_default, 0.07f))) | pointer_cursor |
                    on(at(opt)) | role(mayag::a11y::Role::button) | label(std::string(word) + " themes"))
                .build();
        };
        body.push_back((h(node(chip("All", 0, ThemeGrid::kAll)), node(chip("Dark", 1, ThemeGrid::kDark)),
                          node(chip("Light", 2, ThemeGrid::kLight)))
                        | gap(2) | pad(6, 0, 4, 0))
                           .build());
    }

    // the themes in sight
    std::vector<Node> rows;
    for (std::size_t k = 0; k < ids.size() && k < names.size(); ++k) {
        const int id = ids[k];
        const bool cur = id == chosen, on_it = id == trying;
        std::vector<Node> cells;
        cells.push_back(ThemeSwatch{.theme = &themes::at(static_cast<std::size_t>(id))}.view(c));
        cells.push_back((text_owned(names[k]) | font(l.ui) | when(cur, semibold) | fg(cur || on_it ? face::fg_default : face::fg_dim) |
                         ellipsis | shrink() | min_size(0, 0)).build());
        cells.push_back(spacer().build());
        if (k < notes.size())
            cells.push_back((text_owned(notes[k]) | font(l.ui_small - 0.5f) | fg(face::hush)).build());
        if (cur) cells.push_back(icon(c, Icon::check, 13, Rgb_(face::fg_accent)));
        rows.push_back(ListRow{.look = l, .target = Target{at(id)}, .height = kRow, .gap = 9, .pad_l = 6, .pad_r = 8,
                               .width = inner - 7, .selected = on_it, .lit = cur && !on_it, .floats = true, .label = names[k]}
                           .view(c, std::move(cells)));
    }
    if (rows.empty())
        body.push_back((h(text_owned("No theme is called \u201C" + query + "\u201D") | font(l.ui) | fg(face::fg_dim))
                        | height(kRow * 2) | pad(0, 6) | align(mayag::Align::center))
                           .build());
    else {
        const float track = static_cast<float>(rows.size()) * kRow;
        body.push_back((h(v_list(std::move(rows)),
                          node(Thumb{.track = track, .shown = kRows, .total = matches, .offset = offset, .width = 3}.view(c)))
                        | gap(4))
                           .build());
    }
    body.push_back((h(text<"\u2191 \u2193 try one on   Enter keeps it   Esc closes"> | font(l.ui_small - 0.5f) | fg(face::hush))
                    | pad(7, 6, 3, 6))
                       .build());
    Node panel = Surface{.look = l, .pad = 6, .width = kWidth, .label = "themes", .role = mayag::a11y::Role::list}.view(c, std::move(body));
    // its ground belongs to it: what is tried on stays while the pointer crosses from row to row
    return (h(node(std::move(panel))) | on(at(ThemeGrid::kGround))).build();
}

Node ThemeGrid::view(const Ctx& c) const {
    using namespace mayag::dsl;
    constexpr float tw = ThemeTile::kWidth, tg = 10;
    const auto at = [&](int opt) { return target::PageSetting{window, index, static_cast<std::uint16_t>(opt)}; };
    const int per_row = std::max(1, static_cast<int>((width + tg) / (tw + tg)));
    std::vector<Node> grid, line;
    const auto flush = [&] {
        if (!line.empty()) grid.push_back(h_list(std::move(line), tg).build());
        line.clear();
    };
    const auto tipped = [&](auto tile, bool cur) {
        // (no tip while the list is open: a row there is the same theme, and the tip would sit under its tile)
        return menu_open ? std::move(tile).build() : (std::move(tile) | tooltip(cur ? "The theme in use" : "Click to keep this theme")).build();
    };
    for (std::size_t k = 0; k < ids.size() && k < names.size(); ++k) {
        const int id = ids[k];
        const bool cur = id == chosen;
        Node tile = ThemeTile{.look = look, .theme = &themes::at(static_cast<std::size_t>(id)), .name = names[k], .chosen = cur,
                              .trying = id == trying && !cur}.view(c);
        line.push_back(locked && !cur ? (h(node(std::move(tile))) | opacity(0.45f)).build()
                       : locked       ? std::move(tile)
                                      : tipped(h(node(std::move(tile))) | pointer_cursor | on(at(id)), cur));
        if (static_cast<int>(line.size()) == per_row) flush();
    }
    flush();
    // the ground between the tiles belongs to the grid: a theme being tried on
    // stays on while the pointer crosses from one tile to the next
    return (v_list(std::move(grid), 12) | on(at(kGround))).build();
}

} // namespace eemacs::gui
