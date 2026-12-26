#include <eemacs/gui/widgets/frame/popup/palette/palette.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/kbd/kbd.hpp>
#include <eemacs/gui/widgets/controls/key_hint/key_hint.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

namespace eemacs::gui {

Node Palette::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const float win = window_w > 0 ? window_w : c.size.x;
    const float panel_w = std::clamp(win - 80.0f, 320.0f, 640.0f);
    const float field_font = l.ui + 3;

    // ── the field: what is typed, how many match, the way out ───────────
    std::vector<Node> left;   // the magnifier is for a list to search, not a question
    if (title.empty()) left.push_back(icon(c, Icon::search, 17, Rgb_(face::fg_accent)));
    left.push_back(InputLine{.look = l, .text = input, .placeholder = placeholder, .cursor = cursor, .mark = mark,
                             .size = field_font, .height = 24}.view(c));
    std::vector<Node> right;
    if (!count.empty()) right.push_back((text_owned(count) | font(l.ui_small) | fg(face::fg_faint)).build());
    right.push_back(Kbd{.look = l, .keys = "esc", .size = l.ui_small - 0.5f, .mono = false}.view(c));
    Node header = (h(h_list(std::move(left), 12) | align(mayag::Align::center) | grow() | min_size(0, 0),
                     h_list(std::move(right), 10) | align(mayag::Align::center))
                   | gap(12) | height(l.sp(54)) | pad(0, 18) | align(mayag::Align::center) | text_cursor |
                   on(target::Minibuffer{}) | role(mayag::a11y::Role::text_field) | label(placeholder))
                      .build();

    // ── candidates ──────────────────────────────────────────────────────
    Completions cl = list;
    cl.look = l;
    cl.fixed_w = panel_w;
    if (cl.empty.empty())
        cl.empty = input.empty() ? std::string("Nothing to choose from here") : "Nothing matches \u201C" + input + "\u201D";
    const bool listed = !list.candidates.empty() || title.empty();
    Node body = (h(node(cl.view(c))) | pad(6, 0, 0, 0)).build();

    // ── what the keys do ────────────────────────────────────────────────
    const auto key_hint = [&](std::string_view k, std::string_view what) {
        return KeyHint{.look = l, .keys = std::string(k), .does = std::string(what)}.view(c);
    };
    std::vector<Node> hints;
    if (listed) hints.push_back(key_hint("\u2191\u2193", "move"));
    hints.push_back(key_hint("\u21A9", action));
    hints.push_back(key_hint("esc", this->field && title.empty() ? "close" : "cancel"));
    Node footer = (h(h_list(std::move(hints), 16) | align(mayag::Align::center),
                     spacer(),
                     text_owned(hint) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | shrink())
                   | gap(16) | height(l.sp(36)) | pad(0, 16) | align(mayag::Align::center) |
                   bg(face::fade(face::fg_default, 0.025f)))
                      .build();

    std::vector<Node> parts;
    if (!title.empty())
        parts.push_back((h(text_owned(title) | font(field_font) | semibold | fg(face::fg_default) | ellipsis | shrink() |
                           min_size(0, 0))
                         | pad(16, 18, this->field ? 0.0f : 12.0f, 18)).build());
    if (this->field) parts.push_back(std::move(header)), parts.push_back(Hairline{}.view(c));
    if (listed) parts.push_back(std::move(body)), parts.push_back(Hairline{}.view(c));
    parts.push_back(std::move(footer));
    Node panel = (h(node(Surface{.look = l, .pad = 0, .width = panel_w, .radius = corner(14), .label = "command palette",
                                 .role = mayag::a11y::Role::dialog}.view(c, std::move(parts)))) |
                  radius(corner(14)) | clip)
                     .build();

    // over the window: at the top, or in the middle (Settings › Command palette)
    return Backdrop{.look = l, .window = {win, c.size.y}, .top = l.menu_h + 14, .centred = l.palette_centred,
                    .dim = l.backdrop, .target = target::Backdrop{}}
        .view(c, std::move(panel));
}

} // namespace eemacs::gui
