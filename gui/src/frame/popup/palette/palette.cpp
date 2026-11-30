#include <eemacs/gui/frame/popup/palette/palette.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/text.hpp>

namespace eemacs::gui {

Node Palette::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const float win = window_w > 0 ? window_w : c.size.x;
    const float panel_w = std::clamp(win - 80.0f, 320.0f, 660.0f);
    const float field_font = l.ui + 3;

    // ── the search field ────────────────────────────────────────────────
    const std::size_t at = byte_of_col(input, cursor);
    const float caret_x = l.advance(c, std::string_view(input).substr(0, at), field_font);
    Node typed = input.empty()
        ? (text_owned(placeholder) | font(field_font) | fg(face::fg_faint)).build()
        : (text_owned(input) | font(field_font) | fg(face::fg_default)).build();
    Node field = (z(h(node(std::move(typed))) | height(24) | align(mayag::Align::center),
                    box() | size(2, 20) | radius(1) | bg(face::cursor) | absolute(caret_x, 2))
                  | grow() | min_size(0, 0) | height(24))
                     .build();
    std::vector<Node> right;
    if (!count.empty())
        right.push_back((text_owned(count) | font(l.ui_small) | fg(face::fg_faint)).build());
    right.push_back((h(text<"esc"> | font(l.ui_small - 0.5f) | fg(face::fg_dim)) | sheet::kbd).build());
    Node header = (h(node(icon(c, Icon::search, 17, Rgb_(face::fg_accent))), node(std::move(field)),
                     h_list(std::move(right), 10) | align(mayag::Align::center))
                   | gap(12) | height(54) | pad(0, 18) | align(mayag::Align::center) | text_cursor |
                   on(target::Minibuffer{}) | role(mayag::a11y::Role::text_field) | label(placeholder))
                      .build();

    // ── candidates ──────────────────────────────────────────────────────
    Completions cl = list;
    cl.look = l;
    cl.fixed_w = panel_w;
    Node body = (h(node(cl.view(c))) | pad(6, 0, 0, 0)).build();

    // ── key hints ───────────────────────────────────────────────────────
    const auto hint = [&](std::string_view k, std::string_view what) {
        return (h(h(text_owned(std::string(k)) | font(l.ui_small - 0.5f) | fg(face::fg_dim)) | sheet::kbd,
                  text_owned(std::string(what)) | font(l.ui_small) | fg(face::fg_faint))
                | gap(6) | align(mayag::Align::center))
            .build();
    };
    Node footer = (h(node(hint("\u2191\u2193", "move")), node(hint("\u21A9", "run")), node(hint("esc", "close")),
                     spacer(),
                     text<"Search matches names, descriptions and Lisp symbols"> | font(l.ui_small) |
                         fg(face::fg_faint) | ellipsis | shrink())
                   | gap(16) | height(36) | pad(0, 16) | align(mayag::Align::center) |
                   bg(face::fade(face::fg_default, 0.025f)))
                      .build();

    const auto hair = [] { return (box() | height(1) | bg(face::line_border)).build(); };
    Node panel = (v(node(std::move(header)), node(hair()), node(std::move(body)), node(hair()), node(std::move(footer)))
                  | width(panel_w) | radius(14) | clip | sheet::popup |
                  role(mayag::a11y::Role::dialog) | label("command palette"))
                     .build();

    // A window-sized dim strip: it centres the panel without percentages,
    // darkens the frame behind it (fading in with the panel), and a click on
    // it closes the palette.
    const float win_h = c.size.y;
    return (h(spacer(), v(node(std::move(panel))) | pad(l.menu_h + 14, 0, 0, 0), spacer()) | size(win, win_h) |
            align(mayag::Align::start) | bg(mayag::Color<mayag::Srgb>(0, 0, 0, 0.45f)) | on(target::Backdrop{}))
        .build();
}

} // namespace eemacs::gui
