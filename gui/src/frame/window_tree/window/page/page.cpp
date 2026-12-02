#include <eemacs/gui/frame/window_tree/window/page/page.hpp>

#include <algorithm>

#include <mayag/widget/file_icon.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node Page::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const mayag::ScrollState& st = *scroll;

    // Everything is sized from the viewport layout measured last frame, so
    // the column centres and the cards fall into one or two columns without
    // percentages (a scroll view lays its content out unbounded).
    const float vp_w = st.viewport.x > 0 ? st.viewport.x : c.size.x * 0.5f;
    const float col_w = std::clamp(vp_w - 64.0f, 260.0f, 660.0f);
    const float side = std::max(24.0f, (vp_w - col_w) * 0.5f);
    constexpr float kGap = 10;
    const bool two_up = col_w >= 480;
    const float card_w = two_up ? (col_w - kGap) * 0.5f : col_w;

    const auto section = [&](std::string_view s) {
        return (text_owned(std::string(s)) | font(l.ui_small - 1) | semibold | tracking(0.9f) | fg(face::fg_faint) |
                pad(26, 2, 10, 2)).build();
    };

    std::vector<Node> col;

    // ── hero ─────────────────────────────────────────────────────────────────────
    if (badge) {
        col.push_back((h(h(node(icon(c, *badge, 20, Rgb_(face::fg_accent)))) | size(42, 42) | center | radius(corner(12)) |
                           bg(face::fade(face::fg_accent, 0.14f)),
                         text_owned(title) | font(26) | bold | tracking(-0.3f) | fg(face::fg_default))
                       | gap(14) | align(mayag::Align::center))
                          .build());
    } else {
        col.push_back((h(text<"e"> | font(26) | bold | fg(face::fg_on_accent)) | size(52, 52) | center | radius(corner(15)) |
                       linear_gradient(Rgb_(face::fg_accent), Rgb_(face::fl_function)) | elevation(mayag::var::depth(10)) |
                       role(mayag::a11y::Role::image) | label("eemacs"))
                          .build());
        col.push_back((text_owned(title) | font(30) | bold | tracking(-0.4f) | fg(face::fg_default) | pad(18, 0, 0, 0))
                          .build());
    }
    if (!tagline.empty())
        col.push_back((text_owned(tagline) | font(l.ui + 2) | line_height(1.5f) | fg(face::fg_dim) | wrap_text |
                       width(col_w) | pad(badge ? 12 : 6, 0, 0, 0))
                          .build());

    // ── action cards ─────────────────────────────────────────────────────
    if (!actions.empty()) {
        col.push_back(section("START"));
        std::vector<Node> rows, pair;
        for (std::size_t i = 0; i < actions.size(); ++i) {
            const Action& a = actions[i];
            std::vector<Node> right;
            if (!a.keys.empty())
                right.push_back((h(text_owned(a.keys) | font(l.ui_small) | monospace | fg(face::fg_dim)) | sheet::kbd)
                                    .build());
            const float keys_w = a.keys.empty() ? 0.0f : 12 + 14 + l.advance(c, a.keys, l.ui_small, true);
            const float text_w = std::max(80.0f, card_w - 24 - 34 - 12 - keys_w);
            Node card = (h(h(node(icon(c, a.icon, 16, Rgb_(face::fg_accent)))) | size(34, 34) | center | radius(corner(9)) |
                               bg(face::fade(face::fg_accent, 0.13f)),
                           v(text_owned(a.title) | font(l.ui + 0.5f) | semibold | fg(face::fg_default),
                             text_owned(a.summary) | font(l.ui_small) | line_height(1.35f) | fg(face::fg_faint) |
                                 wrap_text | width(text_w))
                               | gap(3) | grow() | min_size(0, 0),
                           h_list(std::move(right)))
                         | gap(12) | pad(12, 12) | width(card_w) | min_size(0, 64) | align(mayag::Align::center) | radius(corner(11)) |
                         bg(face::fade(face::fg_default, 0.035f)) | border(1, face::line_border) | pointer_cursor |
                         hovered(bg(face::bg_hover), border(1, face::fade(face::fg_accent, 0.55f))) |
                         pressed(bg(face::fade(face::fg_accent, 0.14f))) | transition() |
                         on(target::PageAction{window, static_cast<std::uint8_t>(i)}) |
                         role(mayag::a11y::Role::button) | label(a.title) | tooltip(a.summary, a.keys))
                            .build();
            pair.push_back(std::move(card));
            if (!two_up || pair.size() == 2 || i + 1 == actions.size()) {
                rows.push_back(h_list(std::move(pair), kGap).build());
                pair.clear();
            }
        }
        col.push_back(v_list(std::move(rows), kGap).build());
    }

    // ── recent files ─────────────────────────────────────────────────────
    if (!recent.empty()) {
        col.push_back(section("RECENT"));
        std::vector<Node> rows;
        for (std::size_t i = 0; i < recent.size(); ++i) {
            const Recent& r = recent[i];
            rows.push_back((h(node(file_icon(c.theme, r.name, 13).build()),
                              text_owned(r.name) | font(l.ui) | fg(face::fg_default),
                              text_owned(r.where) | font(l.ui_small) | fg(face::fg_faint) | ellipsis | shrink(),
                              spacer())
                            | gap(10) | height(30) | pad(0, 10) | width(col_w) | align(mayag::Align::center) |
                            sheet::row | on(target::PageRecent{window, static_cast<std::uint8_t>(i)}) |
                            role(mayag::a11y::Role::button) | label(r.name))
                               .build());
        }
        col.push_back(v_list(std::move(rows), 1).build());
    }

    // ── settings tabs: a segmented strip, the open tab's one-line summary ────
    if (!tabs.empty()) {
        // each tab's natural width; on a narrow column the padding gives way first
        float natural = 6;
        for (const auto& t : tabs) natural += l.advance(c, t, l.ui) + 32 + 2;
        const float tpad = natural <= col_w ? 16.0f : std::max(4.0f, 16.0f - (natural - col_w) / (2.0f * tabs.size()));
        std::vector<Node> segs;
        for (std::size_t i = 0; i < tabs.size(); ++i) {
            const bool cur = static_cast<int>(i) == tab;
            auto seg = h(text_owned(tabs[i]) | font(l.ui) | weight(cur ? mayag::FontWeight::semi_bold : mayag::FontWeight::regular) |
                         fg(cur ? face::fg_default : face::fg_dim) | ellipsis | shrink() | min_size(0, 0))
                       | height(30) | pad(0, tpad) | center | radius(l.radius) | shrink() | min_size(0, 0) |
                       role(mayag::a11y::Role::tab) | label(tabs[i]) |
                       on(target::PageTab{window, static_cast<std::uint8_t>(i)});
            segs.push_back(cur ? (std::move(seg) | bg(face::bg_window) | border(1, face::line_strong) | elevation(mayag::var::depth(2))).build()
                               : (std::move(seg) | pointer_cursor | hovered(bg(face::bg_hover))).build());
        }
        col.push_back((h(node((h_list(std::move(segs), 2) | pad(3) | radius(l.radius + 3) | shrink() | min_size(0, 0) |
                               bg(face::fade(face::fg_default, 0.06f)) | role(mayag::a11y::Role::list) |
                               label("Settings sections"))
                                  .build()),
                         spacer())
                       | width(col_w) | pad(22, 0, 0, 0))
                          .build());
        if (!tab_summary.empty())
            col.push_back((text_owned(tab_summary) | font(l.ui_small) | fg(face::fg_faint) | width(col_w) |
                           pad(8, 2, 0, 2))
                              .build());
    }

    // ── settings ───────────────────────────────────────────────────────────
    int flat = 0;
    for (const Group& g : settings) {
        col.push_back(section(g.heading));
        std::vector<Node> rows;
        for (std::size_t k = 0; k < g.items.size(); ++k, ++flat) {
            const Setting& s = g.items[k];
            const bool locked = !s.locked.empty();
            const int index = s.index >= 0 ? s.index : flat;
            const auto at = [&](int opt) {
                return target::PageSetting{window, static_cast<std::uint8_t>(index), static_cast<std::uint8_t>(opt)};
            };
            if (k > 0) rows.push_back((box() | height(1) | bg(face::line_border)).build());

            // the control, and how wide it is (the text wraps in what's left)
            Node control;
            float control_w = 0;
            if (s.themes) {
                control_w = 0;   // previews go on their own line below the text
            } else if (s.options.empty()) {
                const bool on_ = s.value != 0;
                control = (z(box() | size(36, 20) | radius(10) |
                                 bg(on_ ? face::fg_accent : face::fade(face::fg_default, 0.16f)),
                             box() | size(16, 16) | radius(8) | bg(on_ ? face::fg_on_accent : face::fg_dim) |
                                 elevation(mayag::var::depth(2)) | absolute(on_ ? 18.0f : 2.0f, 2.0f))
                           | size(36, 20) | role(mayag::a11y::Role::button) |
                           label(s.title + (on_ ? ": on" : ": off")))
                              .build();
                control_w = 36;
            } else {
                std::vector<Node> segs;
                control_w = 4;
                for (std::size_t o = 0; o < s.options.size(); ++o) {
                    const bool cur = static_cast<int>(o) == s.value;
                    auto seg = h(text_owned(s.options[o]) | font(l.ui_small + 0.5f) |
                                 fg(cur ? face::fg_default : face::fg_dim))
                               | height(24) | pad(0, 11) | center | radius(corner(6)) |
                               role(mayag::a11y::Role::button) | label(s.options[o]);
                    if (cur) segs.push_back((std::move(seg) | bg(face::bg_window) | border(1, face::line_strong) |
                                             elevation(mayag::var::depth(2))).build());
                    else if (locked) segs.push_back(std::move(seg).build());
                    else segs.push_back((std::move(seg) | pointer_cursor | on(at(static_cast<int>(o))) |
                                         hovered(bg(face::bg_hover))).build());
                    control_w += 22 + l.advance(c, s.options[o], l.ui_small + 0.5f) + 2;
                }
                control = (h_list(std::move(segs), 2) | pad(2) | radius(corner(8)) |
                           bg(face::fade(face::fg_default, 0.06f)) | align(mayag::Align::center))
                              .build();
            }
            // a locked setting's control is drawn dimmed and doesn't take clicks
            if (locked && !s.themes) control = (h(node(std::move(control))) | opacity(0.45f)).build();
            else if (s.disabled) control = (h(node(std::move(control))) | opacity(0.5f)).build();

            // a control wider than half the row goes on its own line below the
            // text (a Customize group's many choices), so neither is squeezed
            const bool below = !s.themes && control_w > (col_w - 32) * 0.5f;
            const float text_w = std::max(120.0f, col_w - 32 - (control_w > 0 && !below ? control_w + 16 : 0));
            std::vector<Node> words;
            words.push_back((text_owned(s.title) | font(l.ui + 0.5f) | semibold |
                             fg(s.disabled ? face::fg_dim : face::fg_default)).build());
            if (!s.summary.empty())
                words.push_back((text_owned(s.summary) | font(l.ui_small) | line_height(1.35f) | fg(face::fg_faint) |
                                 wrap_text | width(text_w)).build());
            if (!s.lisp.empty())
                words.push_back((text_owned(s.lisp) | font(l.ui_small - 0.5f) | monospace | fg(face::fl_function) |
                                 ellipsis | width(text_w) | pad(2, 0, 0, 0)).build());
            if (locked)
                // where the value comes from, and a way there
                words.push_back((h(node(icon(c, Icon::file_code, 12, Rgb_(face::fg_warning))),
                                   text_owned(s.locked) | font(l.ui_small) | fg(face::fg_warning),
                                   text<"Edit  \u2192"> | font(l.ui_small) | semibold | fg(face::fg_accent) |
                                       pad(1, 5) | radius(corner(5)) | pointer_cursor |
                                       hovered(bg(face::fade(face::fg_accent, 0.12f))) |
                                       on(target::PageAction{window, static_cast<std::uint8_t>(s.edit_action)}) |
                                       role(mayag::a11y::Role::link) | label("Edit init.el"))
                                 | gap(6) | align(mayag::Align::center) | pad(3, 0, 0, 0) |
                                 tooltip("init.el loads after these settings, so its value wins"))
                                    .build());
            Node text_col = (v_list(std::move(words), 3) | grow() | min_size(0, 0)).build();

            if (s.themes) {
                // previews: a little window in each theme's own colours
                const auto all = themes::all();
                constexpr float tw = 104, th = 64, tg = 10;
                const int per_row = std::max(1, static_cast<int>((col_w - 32 + tg) / (tw + tg)));
                std::vector<Node> grid, line;
                for (std::size_t o = 0; o < s.options.size() && o < all.size(); ++o) {
                    const EmacsTheme& t = *all[o];
                    const bool cur = static_cast<int>(o) == s.value;
                    const auto bar = [&](Rgb col_, float x, float y, float w) {
                        return (box() | size(w, 4) | radius(corner(2)) | bg(col_) | absolute(x, y)).build();
                    };
                    Node preview = (z(box() | size(tw, th) | bg(t.bg_window),
                                      box() | size(tw, 12) | bg(t.bg_bar) | absolute(0, 0),
                                      node(bar(t.fl_keyword, 10, 20, 22)), node(bar(t.fl_function, 36, 20, 38)),
                                      node(bar(t.fl_string, 18, 31, 46)), node(bar(t.fl_comment, 18, 42, 30)),
                                      node(bar(t.fl_type, 10, 53, 26)),
                                      box() | size(6, 6) | radius(3) | bg(t.fg_accent) | absolute(tw - 12, 3))
                                    | size(tw, th) | radius(corner(8)) | clip)
                                       .build();
                    Node tile = (v(h(node(std::move(preview))) | radius(corner(9)) |
                                       border(cur ? 2.0f : 1.0f, cur ? face::fg_accent : face::line_border),
                                   text_owned(std::string(t.name)) | font(l.ui_small - 0.5f) |
                                       fg(cur ? face::fg_default : face::fg_dim) | ellipsis | width(tw))
                                 | gap(6) | role(mayag::a11y::Role::button) | label(std::string(t.name)))
                                    .build();
                    line.push_back(locked && !cur ? (h(node(std::move(tile))) | opacity(0.45f)).build()
                                   : locked       ? std::move(tile)
                                                  : (h(node(std::move(tile))) | pointer_cursor | on(at(static_cast<int>(o))) |
                                                     tooltip(t.chrome.mode == mayag::Mode::dark ? "Dark theme" : "Light theme"))
                                                        .build());
                    if (static_cast<int>(line.size()) == per_row) {
                        grid.push_back(h_list(std::move(line), tg).build());
                        line.clear();
                    }
                }
                if (!line.empty()) grid.push_back(h_list(std::move(line), tg).build());
                rows.push_back((v(node(std::move(text_col)), v_list(std::move(grid), 12)) | gap(12) | pad(14, 16))
                                   .build());
            } else if (below) {
                rows.push_back((v(node(std::move(text_col)), h(node(std::move(control)))) | gap(10) | pad(12, 16)).build());
            } else {
                auto row = h(node(std::move(text_col)), node(std::move(control))) | gap(16) | pad(12, 16) |
                           align(mayag::Align::center) | min_size(0, 56);
                // a switch row toggles wherever you click on it
                rows.push_back(s.options.empty() && !locked
                                   ? (std::move(row) | pointer_cursor | hovered(bg(face::fade(face::fg_default, 0.03f))) |
                                      on(at(0))).build()
                                   : std::move(row).build());
            }
        }
        col.push_back((v_list(std::move(rows)) | width(col_w) | radius(corner(12)) | clip | border(1, face::line_border) |
                       bg(face::fade(face::fg_default, 0.025f)))
                          .build());
    }

    // ── footer ───────────────────────────────────────────────────────────────
    if (!footer.empty()) {
        std::vector<Node> line;
        line.push_back((text_owned(footer) | font(l.ui) | fg(face::fg_faint)).build());
        if (footer_action && !footer_link.empty())
            line.push_back((text_owned(footer_link + "  \u2192") | font(l.ui) | semibold | fg(face::fg_accent) |
                            pad(3, 6) | radius(corner(6)) | pointer_cursor | hovered(bg(face::fade(face::fg_accent, 0.12f))) |
                            transition() |
                            on(target::PageAction{window, static_cast<std::uint8_t>(*footer_action)}) |
                            role(mayag::a11y::Role::link) | label(footer_link))
                               .build());
        col.push_back((h(box() | height(1) | width(col_w) | bg(face::line_border)) | pad(30, 0, 14, 0)).build());
        col.push_back((h_list(std::move(line), 4) | align(mayag::Align::center)).build());
    }

    Node column = (v_list(std::move(col)) | width(col_w) | pad(54, 0, 64, 0)).build();
    // The side margins go on the CONTENT, never on the scroll node: a scroll
    // view measures its viewport inside its own padding, and `side` is computed
    // from that measurement, so padding there fed the answer back into the
    // question (wide pane: viewport 1700 -> side 520 -> viewport 660 -> side 32
    // -> viewport 1636 ...) and the page flipped between centred and left-aligned
    // every frame. Here the viewport is the pane's full width whatever `side` is.
    Node content = (h(node(std::move(column))) | pad(0, side, 0, side)).build();
    return (h(node(std::move(content))) | mayag::dsl::scroll(st, mayag::ScrollAxis::vertical) | grow() |
            min_size(0, 0) | clip | bg(active ? face::bg_window : face::bg_window_dim) |
            on(target::TextArea{window}) | role(mayag::a11y::Role::group) | label(title))
        .build();
}

} // namespace eemacs::gui
