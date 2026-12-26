#include <eemacs/gui/widgets/frame/window_tree/window/page/extension_row/extension_row.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/pill/pill.hpp>
#include <eemacs/gui/widgets/controls/switch/switch.hpp>

namespace eemacs::gui {

Node ExtensionRow::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const Extension& e = extension;
    const auto act = [&](Do what) { return target::Act{what, static_cast<std::uint16_t>(index)}; };
    const auto pill = [&](std::string_view s, bool primary, target::Act to) {
        return Pill{.look = l, .text = std::string(s), .primary = primary, .target = to}.view(c);
    };

    std::vector<Node> head;
    head.push_back((text_owned(e.name) | font(l.ui + 0.5f) | semibold | fg(face::fg_default)).build());
    if (!e.version.empty())
        head.push_back((text_owned(e.version) | font(l.ui_small - 0.5f) | monospace | fg(face::fg_faint)).build());
    if (!e.source.empty())
        head.push_back(Badge{.look = l, .text = e.source, .kind = Badge::Kind::pill}.view(c));

    std::vector<Node> right;
    if (e.extra == 1)
        right.push_back(e.on ? (h(node(icon(c, Icon::check, 13, Rgb_(face::fg_success))),
                                  text<"In Use"> | font(l.ui_small + 0.5f) | semibold | fg(face::fg_success))
                                | gap(5) | height(26) | pad(0, 10) | center | radius(corner(7)) | pointer_cursor |
                                hovered(bg(face::bg_hover)) | on(act(Do::ext_extra)) |
                                role(mayag::a11y::Role::button) | label(e.name + ": theme in use") |
                                tooltip("Go back to the editor's own theme"))
                                   .build()
                             : pill("Use Theme", false, act(Do::ext_extra)));
    else if (e.extra == 2)
        right.push_back((h(text_owned(std::string(e.on ? "On" : "Off")) | font(l.ui_small) | fg(face::fg_dim),
                           node(Switch{.on = e.on}.view(c)))
                         | gap(8) | align(mayag::Align::center) | pointer_cursor | on(act(Do::ext_extra)) |
                         role(mayag::a11y::Role::button) | label(e.name + (e.on ? ": on" : ": off")) |
                         tooltip(e.on ? "Switch it off" : "Switch it on, now and every time the editor starts"))
                            .build());
    switch (e.state) {
        case 0: right.push_back(pill("Install", true, act(Do::ext_act))); break;
        case 1: right.push_back(pill("Remove", false, act(Do::ext_act))); break;
        case 2:
            right.push_back((text<"Installing\u2026"> | font(l.ui_small + 0.5f) | fg(face::fg_accent) | pad(0, 6)).build());
            break;
        default:
            right.push_back((text<"Built in"> | font(l.ui_small + 0.5f) | fg(face::fg_faint) | pad(0, 6)).build());
            break;
    }
    const float right_w = (e.extra ? 110.0f : 0.0f) + 96.0f;
    auto row = h(box() | size(3, 30) | radius(2) | bg(selected ? face::fg_accent : face::fade(face::fg_accent, 0.0f)),
                 v(h_list(std::move(head), 8) | align(mayag::Align::center),
                   text_owned(e.summary) | font(l.ui_small) | fg(face::fg_faint) | ellipsis |
                       mayag::dsl::width(std::max(80.0f, width - 44 - right_w)))
                     | gap(4) | grow() | min_size(0, 0),
                 h_list(std::move(right), 10) | align(mayag::Align::center))
               | gap(12) | height(kHeight) | pad(0, 14, 0, 6) | align(mayag::Align::center) | pointer_cursor |
               on(act(Do::ext_select)) | role(mayag::a11y::Role::list_item) | label(e.name);
    return selected ? (std::move(row) | bg(face::fade(face::fg_accent, 0.09f))).build()
                    : (std::move(row) | hovered(bg(face::fade(face::fg_default, 0.03f)))).build();
}

} // namespace eemacs::gui
