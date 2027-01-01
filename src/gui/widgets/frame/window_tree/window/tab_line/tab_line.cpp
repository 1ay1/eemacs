#include <eemacs/gui/widgets/frame/window_tree/window/tab_line/tab_line.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>
#include <eemacs/gui/widgets/controls/hairline/hairline.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

#include <algorithm>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node TabLine::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    const Look& l = look;
    const int n = static_cast<int>(tabs.size());

    // Natural tab widths: pad + icon + gap + label + gap + close + pad (+ separator).
    // (without icons a tab is that much narrower)
    const float kChrome = FileTab::kChrome - (l.tab_icons || (buttons && buttons->terminal) ? 0.0f : 23.0f);
    constexpr float kMax = 220, kMore = 44;
    std::vector<float> w(static_cast<std::size_t>(n));
    for (int k = 0; k < n; ++k)
        w[static_cast<std::size_t>(k)] = std::min(kMax, kChrome + l.advance(c, tabs[static_cast<std::size_t>(k)].text(), l.ui) + (tabs[static_cast<std::size_t>(k)].preview ? 8 : 0));   // italic runs wider

    // Keep the current tab, then grow the shown range outward while it fits.
    // (current < 0: the window shows no file tab — Settings, *scratch* — so
    // none is highlighted; the range starts from the first.)
    const int cur = std::clamp(current, 0, std::max(0, n - 1));
    const bool any_current = current >= 0 && current < n;
    // A narrow pane (three side by side, a third of a tiled screen) keeps its
    // tab: back / forward go first, then new file / split (the menus and the
    // keys still do all four), and nothing is drawn over anything else.
    const bool term = buttons && buttons->terminal;
    const bool nav = buttons && !term && avail >= 300;
    const bool acts = buttons && avail >= (term ? 120.0f : 200.0f);
    // the preview's button says its name where there is room to
    using Offer = eemacs::core::BufferView::Offer;
    const Offer offer = acts && !term ? buttons->preview : Offer::none;
    const bool to_text = offer == Offer::text, worded = avail >= 380;
    const std::string_view word = to_text ? "Text" : "Preview";
    const float preview_w = offer == Offer::none ? 0 : worded ? l.advance(c, word, l.ui_small) + 14 + 5 + 2 * 8 + 6 : 24;
    const float budget = avail - kMore - (nav ? 2 * 24 + 8 : 0) - (acts ? (term ? 24 : 2 * 24 + preview_w) + 8 : 0);
    // the current tab is always shown; on a narrow pane it shrinks (its label ellipsizes)
    if (n > 0) w[static_cast<std::size_t>(cur)] = std::max(44.0f, std::min(w[static_cast<std::size_t>(cur)], budget));
    int lo = cur, hi = cur + 1;
    float used = n > 0 ? w[static_cast<std::size_t>(cur)] : 0;
    for (bool grew = true; grew;) {
        grew = false;
        if (hi < n && used + w[static_cast<std::size_t>(hi)] <= budget) { used += w[static_cast<std::size_t>(hi++)]; grew = true; }
        if (lo > 0 && used + w[static_cast<std::size_t>(lo - 1)] <= budget) { used += w[static_cast<std::size_t>(--lo)]; grew = true; }
    }
    const int hidden = n - (hi - lo);

    std::vector<Node> kids;
    for (int k = lo; k < hi; ++k) {
        kids.push_back(FileTab{.look = l, .window = window, .index = static_cast<std::uint8_t>(k),
                               .tab = tabs[static_cast<std::size_t>(k)], .current = any_current && k == cur, .active = active,
                               .lifted = k == lifted, .width = w[static_cast<std::size_t>(k)]}.view(c));
        kids.push_back(Hairline{.down = true, .length = l.tab_h - 14}.view(c));
    }
    if (hidden > 0) {
        // the tabs there is no room for: a click lists the open files, to pick one
        kids.push_back((h(node(Chip{.look = l, .target = target::PaneAct{window, Do::more_tabs},
                                    .tip = std::to_string(hidden) + (l.plain ? " more open files \u2014 click to pick one" : " more buffers in this window"),
                                    .height = 22, .pad_x = 7}
                                   .view(c, (text_owned("+" + std::to_string(hidden)) | font(l.ui_small) | semibold | fg(face::fg_dim)).build()))) |
                        margin(0, 4))
                           .build());
    }
    // `avail` is last frame's width: right after a resize the tabs may not fit for a frame, so clip
    const auto button = [&](Icon i, Do what, bool enabled, std::string_view tip, std::string_view keys) {
        return IconButton{.icon = i, .target = target::PaneAct{window, what}, .tip = std::string(tip), .keys = std::string(keys),
                          .enabled = enabled}.view(c);
    };
    const auto preview = [&]() -> Node {
        if (offer == Offer::none) return box().build();
        const Icon i = to_text ? Icon::file_code : Icon::eye;
        const bool open = offer == Offer::shown;
        const std::string_view tip = to_text ? "Back to the Text" : open ? "Close the Preview" : "Preview Beside", keys = to_text ? "Ctrl+Shift+V" : open ? "" : "Ctrl+K V";
        const auto ink = open ? face::fg_accent : face::fg_default;
        auto b = h(node(mayag::dsl::icon(c, i, 14, mayag::Color<mayag::Srgb>(ink))),
                   node(worded ? (text_owned(std::string(word)) | font(l.ui_small) | semibold | fg(ink)).build() : box().build())) |
                 gap(worded ? 5.0f : 0.0f) | height(22) | pad(0, worded ? 8.0f : 5.0f) | margin(0, worded ? 6.0f : 0.0f, 0, 0) | center | sheet::button |
                 when(open, bg(face::fade(face::fg_accent, 0.16f))) | tooltip(std::string(tip), std::string(keys)) |
                 role(mayag::a11y::Role::button) | label(std::string(tip)) | on(Target{target::PaneAct{window, Do::preview}});
        return std::move(b).build();
    };
    Node before = nav ? (h(node(button(Icon::chevron_left, Do::back, buttons->back, "Go Back", "Ctrl+Alt+-")),
                               node(button(Icon::chevron_right, Do::forward, buttons->forward, "Go Forward", "Ctrl+Alt+_")))
                             | pad(0, 4) | align(mayag::Align::center)).build()
                          : box().build();
    Node after = acts && term
                     ? (h(node(button(Icon::plus, Do::new_terminal, true, "New Terminal", "Ctrl+Shift+`"))) | pad(0, 4) |
                        align(mayag::Align::center)).build()
                 : acts ? (h(node(preview()),
                              node(button(Icon::plus, Do::new_file, true, "New File", "Ctrl+N")),
                              node(button(Icon::split_h, Do::split, true, "Split Pane", "Ctrl+\\")))
                            | pad(0, 4) | align(mayag::Align::center)).build()
                         : box().build();
    return (h(node(std::move(before)), h_list(std::move(kids)) | align(mayag::Align::center) | shrink() | min_size(0, 0) | clip, spacer(),
              node(std::move(after)))
            | height(l.tab_h) | width(pct(100)) | min_size(0, 0) | clip | bg(face::bg_bar) |
            role(mayag::a11y::Role::list) | label("buffers in window"))
        .build();
}

} // namespace eemacs::gui
