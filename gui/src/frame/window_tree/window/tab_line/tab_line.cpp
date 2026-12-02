#include <eemacs/gui/frame/window_tree/window/tab_line/tab_line.hpp>

#include <algorithm>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node TabLine::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const int n = static_cast<int>(tabs.size());

    // Natural tab widths: pad + icon + gap + label + gap + close + pad (+ separator).
    constexpr float kChrome = 10 + 16 + 7 + 7 + 18 + 10 + 1, kMax = 220, kMore = 44;
    std::vector<float> w(static_cast<std::size_t>(n));
    for (int k = 0; k < n; ++k)
        w[static_cast<std::size_t>(k)] = std::min(kMax, kChrome + l.advance(c, tabs[static_cast<std::size_t>(k)].name, l.ui));

    // Keep the current tab, then grow the shown range outward while it fits.
    // (current < 0: the window shows no file tab — Settings, *scratch* — so
    // none is highlighted; the range starts from the first.)
    const int cur = std::clamp(current, 0, std::max(0, n - 1));
    const bool any_current = current >= 0 && current < n;
    const float budget = avail - kMore;
    // the current tab is always shown; on a narrow pane it shrinks (its label ellipsizes)
    if (n > 0) w[static_cast<std::size_t>(cur)] = std::max(60.0f, std::min(w[static_cast<std::size_t>(cur)], budget));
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
        const auto i = static_cast<std::uint8_t>(k);
        const auto& tab = tabs[static_cast<std::size_t>(k)];
        const bool is_cur = any_current && k == cur;

        // close affordance: × on the current tab; a dot on modified tabs that
        // turns into × when the tab is hovered (group_hovered).
        Node close = (h(node(icon(c, Icon::close, 12, Rgb_(face::fg_dim))))
                      | size(18, 18) | center | sheet::icon_button |
                      opacity(is_cur ? 1.0f : 0.0f) | group_hovered(opacity(1.0f)) | transition() |
                      tooltip("Close buffer") | on(target::BufferTabClose{window, i}))
                         .build();
        Node mark = tab.modified
            ? (z(node(std::move(close)),
                 h(box() | size(8, 8) | radius(4) | bg(face::fg_warning)) | size(18, 18) | center |
                     group_hovered(opacity(0.0f)) | transition())).build()
            : std::move(close);

        auto body = h(node(file_icon(c.theme, tab.name, 12).build()),
                      text_owned(tab.name) | font(l.ui) | fg(is_cur ? face::fg_default : face::fg_dim) | ellipsis |
                          shrink() | min_size(0, 0),
                      node(std::move(mark)))
                    | gap(7) | pad(0, 10) | height(l.tab_h) | width(w[static_cast<std::size_t>(k)] - 1) |
                    align(mayag::Align::center) | group() | pointer_cursor | on(target::BufferTab{window, i}) |
                    role(mayag::a11y::Role::tab) | label(tab.name);
        if (is_cur) {
            kids.push_back((z(node((std::move(body) | bg(active ? face::bg_window : face::bg_window_dim)).build()),
                              box() | width(pct(100)) | height(2) | bg(active ? face::fg_accent : face::fg_faint) |
                                  absolute(0, 0))).build());
        } else {
            kids.push_back((std::move(body) | hovered(bg(face::fade(face::fg_default, 0.04f))) | transition()).build());
        }
        kids.push_back((box() | size(1, l.tab_h - 14) | bg(face::line_border)).build());
    }
    if (hidden > 0) {
        // the first hidden tab after the shown range (or before it), so a click steps the strip
        const int next = hi < n ? hi : lo - 1;
        kids.push_back((h(text_owned("+" + std::to_string(hidden)) | font(l.ui_small) | semibold | fg(face::fg_dim))
                        | size(kMore - 8, 22) | center | margin(0, 4) | sheet::chip |
                        tooltip(std::to_string(hidden) + " more buffers in this window") |
                        on(target::BufferTab{window, static_cast<std::uint8_t>(next)}))
                           .build());
    }
    // `avail` is last frame's width: right after a resize the tabs may not fit for a frame, so clip
    return (h(h_list(std::move(kids)) | align(mayag::Align::center) | shrink() | min_size(0, 0) | clip, spacer())
            | height(l.tab_h) | width(pct(100)) | min_size(0, 0) | clip | bg(face::bg_bar) |
            role(mayag::a11y::Role::list) | label("buffers in window"))
        .build();
}

} // namespace eemacs::gui
