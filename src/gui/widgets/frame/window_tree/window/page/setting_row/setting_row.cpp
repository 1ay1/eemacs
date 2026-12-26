#include <eemacs/gui/widgets/frame/window_tree/window/page/setting_row/setting_row.hpp>

#include <algorithm>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/choices/choices.hpp>
#include <eemacs/gui/widgets/controls/pill/pill.hpp>
#include <eemacs/gui/widgets/controls/switch/switch.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/theme_grid/theme_grid.hpp>

namespace eemacs::gui {

Node SettingRow::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const Setting& s = setting;
    const float col_w = width;
    const bool locked = !s.locked.empty();
    const auto at = [&](int opt) {
        return target::PageSetting{window, static_cast<std::uint8_t>(index), static_cast<std::uint16_t>(opt)};
    };

    // the control, and how wide it is (the text wraps in what's left)
    Node control;
    float control_w = 0;
    if (s.themes) {
        // the dropdown at the row's right (under the text where there is no room beside it)
        control_w = 250;
        control = ThemeButton{.look = l, .window = window, .index = static_cast<std::uint8_t>(index),
                              .theme = &themes::at(static_cast<std::size_t>(std::max(0, s.value))), .name = s.theme_name,
                              .open = s.theme_open, .locked = locked}.view(c);
    } else if (s.options.empty()) {
        const bool on_ = s.value != 0;
        control = Switch{.on = on_, .label = s.title + (on_ ? ": on" : ": off")}.view(c);
        control_w = Switch::kWidth;
    } else {
        Choices ch{.look = l, .locked = locked, .max_w = col_w - 32};
        for (std::size_t o = 0; o < s.options.size(); ++o) {
            const int oid = o < s.ids.size() ? s.ids[o] : static_cast<int>(o);
            if (oid == s.value) ch.chosen = static_cast<int>(o);
            ch.options.push_back({.label = s.options[o],
                                  .color = o < s.colors.size() ? std::optional<Rgb>(s.colors[o]) : std::nullopt,
                                  .target = at(oid)});
        }
        control_w = ch.width(c);
        control = ch.view(c);
    }
    // a locked setting's control is drawn dimmed and doesn't take clicks
    if (locked && !s.themes) control = (h(node(std::move(control))) | opacity(0.45f)).build();
    else if (s.disabled) control = (h(node(std::move(control))) | opacity(0.5f)).build();

    // a control wider than half the row goes on its own line below the
    // text (a Customize group's many choices), so neither is squeezed
    const bool below = control_w > (col_w - 32) * 0.5f;
    const float text_w = std::max(120.0f, col_w - 32 - (control_w > 0 && !below ? control_w + 16 : 0));
    std::vector<Node> words;
    words.push_back((text_owned(s.title) | font(l.ui + 0.5f) | semibold |
                     fg(s.disabled ? face::fg_dim : face::fg_default)).build());
    if (!s.summary.empty())
        words.push_back((text_owned(s.summary) | font(l.ui_small) | line_height(1.35f) | fg(face::fg_faint) |
                         wrap_text | mayag::dsl::width(text_w)).build());
    if (!s.lisp.empty())
        words.push_back((text_owned(s.lisp) | font(l.ui_small - 0.5f) | monospace | fg(face::fl_function) |
                         ellipsis | mayag::dsl::width(text_w) | pad(2, 0, 0, 0)).build());
    if (locked)
        // where the value comes from, and a way there
        words.push_back((h(node(icon(c, Icon::file_code, 12, Rgb_(face::fg_warning))),
                           text_owned(s.locked) | font(l.ui_small) | fg(face::fg_warning),
                           node(Link{.look = l, .text = "Edit  \u2192",
                                     .target = target::PageSetting{window, static_cast<std::uint8_t>(index), kEdit},
                                     .label = "Edit init.el", .small = true}.view(c)))
                         | gap(6) | align(mayag::Align::center) | pad(3, 0, 0, 0) |
                         tooltip("init.el loads after these settings, so its value wins"))
                            .build());
    Node text_col = (v_list(std::move(words), 3) | grow() | min_size(0, 0)).build();

    if (s.themes) {
        Node grid = ThemeGrid{.look = l, .window = window, .index = static_cast<std::uint8_t>(index), .ids = s.ids,
                              .names = s.options, .chosen = s.value, .trying = s.theme_trying, .locked = locked,
                              .menu_open = s.theme_open, .width = col_w - 32}.view(c);
        Node head = below ? (v(node(std::move(text_col)), h(node(std::move(control)))) | gap(10)).build()
                          : (h(node(std::move(text_col)), node(std::move(control))) | gap(16) | align(mayag::Align::center)).build();
        return (v(node(std::move(head)), node(std::move(grid))) | gap(14) | pad(14, 16)).build();
    }
    if (below) return (v(node(std::move(text_col)), h(node(std::move(control)))) | gap(10) | pad(12, 16)).build();
    auto row = h(node(std::move(text_col)), node(std::move(control))) | gap(16) | pad(12, 16) |
               align(mayag::Align::center) | min_size(0, 56);
    // a switch row toggles wherever you click on it
    return s.options.empty() && !locked
               ? (std::move(row) | pointer_cursor | hovered(bg(face::fade(face::fg_default, 0.03f))) | on(at(0))).build()
               : std::move(row).build();
}

} // namespace eemacs::gui
