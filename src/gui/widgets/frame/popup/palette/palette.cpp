#include <eemacs/gui/widgets/frame/popup/palette/palette.hpp>

#include <algorithm>
#include <cmath>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/backdrop/backdrop.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/key_hint/key_hint.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>
#include <eemacs/gui/widgets/controls/text_field/text_field.hpp>

namespace eemacs::gui {

Node Palette::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const float win = window_w > 0 ? window_w : c.size.x;
    const bool asks = !title.empty();   // a question, not a list to search
    const float panel_w = std::clamp(win - 80.0f, 320.0f, asks && small ? 460.0f : 680.0f);
    const float head_h = l.sp(54), foot_h = l.sp(38);
    // a little way down the window, but never so far that a full list has no room
    const float full = head_h + foot_h + l.sp(32) * 10 + 28;
    const float top = std::max(l.menu_h + 14, std::round(std::min(c.size.y * 0.12f, c.size.y - full - 24)));

    // ── what is asked, and what is typed ────────────────────────────────
    std::vector<Node> parts;
    const auto line = [&] { return Hairline{.ink = face::fade(face::fg_default, 0.09f)}.view(c); };
    const auto typed = [&](Node inside) {
        return (h(node(std::move(inside))) | text_cursor | on(target::Minibuffer{}) | role(mayag::a11y::Role::text_field) |
                label(asks ? title : placeholder))
            .build();
    };
    if (asks) {
        parts.push_back((h(text_owned(title) | font(l.ui + 2) | semibold | fg(face::fg_default) | clamp_lines(6) | shrink() | min_size(0, 0))
                         | pad(16, 18, field ? 12.0f : 6.0f, 18)).build());
        if (field) {
            const float fh = l.sp(36);
            parts.push_back((h(node(typed((h(node(InputLine{.look = l, .text = input, .placeholder = placeholder, .cursor = cursor, .mark = mark,
                                                            .size = l.ui + 1, .height = fh - 6}.view(c))) |
                                           grow() | height(fh) | pad(0, 11) | align(mayag::Align::center) | radius(corner(8)) |
                                           bg(face::fade(face::fg_default, 0.05f)) | border(1.5f, face::fade(face::fg_accent, 0.75f)))
                                              .build())) | grow())
                             | pad(0, 18, 14, 18)).build());
        }
    } else {
        parts.push_back(typed((h(node(icon(c, Icon::search, 17, Rgb_(face::hush))),
                                 node(InputLine{.look = l, .text = input, .placeholder = placeholder, .cursor = cursor, .mark = mark,
                                                .size = l.ui + 3, .height = 26}.view(c)))
                               | gap(12) | grow() | height(head_h) | pad(0, 18) | align(mayag::Align::center))
                                  .build()));
        parts.push_back(line());
    }

    // ── candidates ──────────────────────────────────────────────────────
    const bool listed = !list.candidates.empty() || !asks;
    if (listed) {
        Completions cl = list;
        cl.look = l;
        cl.fixed_w = panel_w;
        cl.max_h = std::max(l.sp(32) * 3, c.size.y - (l.palette_centred ? 24.0f : top) - 24 - head_h - foot_h - 14);
        cl.steady = l.palette_centred && !asks;   // (in the middle, a list growing and shrinking would move the field)
        if (cl.empty.empty())
            cl.empty = input.empty() ? std::string("Nothing to choose from here") : "Nothing matches \u201C" + input + "\u201D";
        parts.push_back(cl.view(c));
        if (!asks) parts.push_back(line());
    }

    // ── a word of help (once something is typed: how many match), the keys ──
    std::vector<Node> hints;
    const auto key_hint = [&](std::string_view k, std::string_view what) {
        hints.push_back(KeyHint{.look = l, .keys = std::string(k), .does = std::string(what)}.view(c));
    };
    if (!list.candidates.empty()) key_hint("\u2191\u2193", "move");
    if (!list.candidates.empty() || asks || !list.empty.empty()) key_hint("\u21A9", action);   // (its own word for none: Enter takes what is typed)
    key_hint("esc", asks ? "cancel" : "close");
    const std::string& aside = input.empty() || count.empty() ? hint : count;
    parts.push_back((h(text_owned(aside) | font(l.ui_small) | fg(face::hush) | ellipsis | shrink() | min_size(0, 0),
                       spacer(),
                       h_list(std::move(hints), 14) | align(mayag::Align::center))
                     | gap(16) | height(foot_h) | pad(0, 14, 0, 18) | align(mayag::Align::center) |
                     bg(face::fade(face::fg_default, 0.025f)))
                        .build());

    // (what it holds is cut to its corners, not the panel itself: that would cut off its shadow)
    std::vector<Node> held;
    held.push_back((v_list(std::move(parts)) | radius(corner(13)) | clip).build());
    Node panel = Surface{.look = l, .pad = 0, .width = panel_w, .radius = corner(14), .label = "command palette",
                         .role = mayag::a11y::Role::dialog}.view(c, std::move(held));

    // over the window: near the top, or in the middle (Settings › Command palette)
    return Backdrop{.look = l, .window = {win, c.size.y}, .top = top, .centred = l.palette_centred,
                    .dim = l.backdrop, .target = target::Backdrop{}}
        .view(c, std::move(panel));
}

} // namespace eemacs::gui
