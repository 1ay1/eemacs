#include <eemacs/gui/widgets/frame/window_tree/window/page/page.hpp>
#include <eemacs/gui/widgets/controls/surface/surface.hpp>

#include <algorithm>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/pill/pill.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/footer/footer.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/hero/hero.hpp>
#include <eemacs/gui/widgets/frame/window_tree/window/page/section_tabs/section_tabs.hpp>

namespace eemacs::gui {

Node Page::view(const Ctx& c) const {
    using namespace mayag::dsl;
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

    const auto section = [&](std::string_view s) { return SectionLabel{.look = l, .text = std::string(s)}.view(c); };
    // a group of rows: one card, a hairline between rows
    const auto card = [&](std::vector<Node> rows) { return Card{.width = col_w}.view(c, std::move(rows)); };

    std::vector<Node> col;
    col.push_back(PageHero{.look = l, .title = title, .tagline = tagline, .badge = badge, .width = col_w}.view(c));

    // ── things to do, one or two to a line ───────────────────────────────
    if (!actions.empty()) {
        col.push_back(section("START"));
        std::vector<Node> rows, pair;
        for (std::size_t i = 0; i < actions.size(); ++i) {
            pair.push_back(ActionCard{.look = l, .window = window, .index = static_cast<std::uint8_t>(i),
                                      .action = actions[i], .width = card_w}.view(c));
            if (!two_up || pair.size() == 2 || i + 1 == actions.size()) {
                rows.push_back(h_list(std::move(pair), kGap).build());
                pair.clear();
            }
        }
        col.push_back(v_list(std::move(rows), kGap).build());
    }

    if (!recent.empty()) {
        col.push_back(section("RECENT"));
        std::vector<Node> rows;
        for (std::size_t i = 0; i < recent.size(); ++i)
            rows.push_back(RecentRow{.look = l, .window = window, .index = static_cast<std::uint8_t>(i),
                                     .file = recent[i], .width = col_w}.view(c));
        col.push_back(v_list(std::move(rows), 1).build());
    }

    if (search) col.push_back(SearchBox{.look = l, .search = *search, .active = active, .width = col_w}.view(c));

    if (!tabs.empty())
        col.push_back(SectionTabs{.look = l, .window = window, .tabs = tabs, .current = tab, .summary = tab_summary,
                                  .width = col_w}.view(c));

    // ── extensions: what happened, then a row each ───────────────────────
    if (search) {
        col.push_back((h(text_owned(search->note) | font(l.ui_small) | fg(face::fg_dim) | ellipsis | width(col_w - 4))
                       | height(38) | pad(0, 2) | align(mayag::Align::center))
                          .build());
        std::vector<Node> rows;
        for (std::size_t i = 0; i < extensions.size(); ++i) {
            rows.push_back(ExtensionRow{.look = l, .index = i, .extension = extensions[i],
                                        .selected = static_cast<int>(i) == selected, .width = col_w}.view(c));
        }
        if (!rows.empty()) col.push_back(card(std::move(rows)));
    }

    // ── settings, a card a group ─────────────────────────────────────────
    int flat = 0;
    for (const Group& g : settings) {
        col.push_back(section(g.heading));
        std::vector<Node> rows;
        for (std::size_t k = 0; k < g.items.size(); ++k, ++flat) {
            const Setting& s = g.items[k];
            rows.push_back(SettingRow{.look = l, .window = window, .setting = s, .index = s.index >= 0 ? s.index : flat,
                                      .width = col_w}.view(c));
        }
        col.push_back(card(std::move(rows)));
    }

    if (!footer.empty())
        col.push_back(PageFooter{.look = l, .window = window, .text = footer, .link = footer_link, .action = footer_action,
                                 .width = col_w}.view(c));

    Node column = (v_list(std::move(col)) | width(col_w) | pad(54, 0, 64, 0)).build();
    // The side margins go on the CONTENT, never on the scroll node: a scroll
    // view measures its viewport inside its own padding, and `side` is computed
    // from that measurement, so padding there fed the answer back into the
    // question (wide pane: viewport 1700 -> side 520 -> viewport 660 -> side 32
    // -> viewport 1636 ...) and the page flipped between centred and left-aligned
    // every frame. Here the viewport is the pane's full width whatever `side` is.
    Node content = (h(node(std::move(column))) | pad(0, side, 0, side)).build();
    if (active) {   // the accent's light, falling from the top of the page behind its title
        const float glow = badge ? 0.08f : 0.14f, high = badge ? 300.0f : 460.0f;
        std::vector<Node> lit;
        lit.push_back((box() | size(vp_w, high) | absolute(0, 0) |
                       radial_gradient(mayag::var::tint(mayag::var::accent, glow), mayag::var::background, {0.5f, 0.0f}, 0.95f)).build());
        lit.push_back(std::move(content));
        content = h_list(std::move(lit)).build();
    }
    return (h(node(std::move(content))) | mayag::dsl::scroll(st, mayag::ScrollAxis::vertical) | grow() |
            min_size(0, 0) | clip | bg(active ? face::bg_window : face::bg_window_dim) |
            on(target::TextArea{window}) | role(mayag::a11y::Role::group) | label(title))
        .build();
}

} // namespace eemacs::gui
