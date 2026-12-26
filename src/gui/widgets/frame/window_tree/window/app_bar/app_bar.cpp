#include <eemacs/gui/widgets/frame/window_tree/window/app_bar/app_bar.hpp>

#include <algorithm>
#include <string_view>
#include <utility>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

namespace {
/// The icons a bar may name (Lisp says them by these names).
[[nodiscard]] mayag::dsl::Icon icon_named(std::string_view name) {
    using I = mayag::dsl::Icon;
    static constexpr std::pair<std::string_view, I> kIcons[] = {
        {"check", I::check}, {"link", I::link}, {"file", I::file}, {"files", I::files}, {"folder", I::folder}, {"trash", I::trash},
        {"pencil", I::pencil}, {"refresh", I::refresh}, {"list_tree", I::list_tree}, {"settings", I::settings}, {"close", I::close},
        {"chevron_down", I::chevron_down}, {"chevron_up", I::chevron_up}, {"chevron_left", I::chevron_left}, {"chevron_right", I::chevron_right},
        {"undo", I::undo}, {"replace", I::replace}, {"external", I::external}, {"copy", I::copy}, {"minus", I::minus}, {"plus", I::plus},
        {"clock", I::clock}, {"search", I::search}, {"star", I::star}, {"sparkles", I::sparkles}, {"circle_alert", I::circle_alert},
        {"circle_x", I::circle_x}, {"arrow_up", I::arrow_up}, {"arrow_down", I::arrow_down}, {"info", I::info}, {"eye", I::eye},
        {"globe", I::globe}, {"home", I::home}, {"terminal", I::terminal}};
    for (const auto& [n, i] : kIcons)
        if (n == name) return i;
    return I::command;
}
} // namespace

Node AppBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    constexpr float kPad = 10, kGap = 4, kIcon = 13, kIconGap = 6, kMenuW = 32;

    // as many as fit, whole; the rest wait in the menu at the end
    const auto wide = [&](const Item& it) { return l.advance(c, it.label, l.ui) + kIcon + kIconGap + 2 * kPad; };
    const float room = (avail > 0 ? avail : c.size.x) - 20;
    float all = 0;
    for (const auto& it : items) all += wide(it) + kGap;
    std::size_t shown = items.size();
    if (all > room) {
        float used = kMenuW;
        for (shown = 0; shown < items.size() && used + wide(items[shown]) + kGap <= room; ++shown) used += wide(items[shown]) + kGap;
    }

    std::vector<Node> cells;
    for (std::size_t i = 0; i < shown; ++i) {
        const Item& it = items[i];
        const auto ink = it.primary ? face::fg_accent : it.enabled ? face::fg_default : face::fg_faint;
        auto b = h(node(icon(c, icon_named(it.icon), kIcon, Rgb_(it.primary ? face::fg_accent : it.enabled ? face::fg_dim : face::fg_faint))),
                   text_owned(it.label) | font(l.ui) | when(it.primary, semibold) | fg(ink))
                 | gap(kIconGap) | align(mayag::Align::center) | height(l.sp(28)) | pad(0, kPad) | radius(corner(7)) |
                 bg(face::fade(it.primary ? face::fg_accent : face::fg_default, it.primary ? 0.14f : 0.0f)) |
                 role(mayag::a11y::Role::button) | label(it.label);
        if (!it.enabled) { cells.push_back(std::move(b).build()); continue; }
        auto live = std::move(b) | hovered(bg(face::fade(it.primary ? face::fg_accent : face::fg_default, it.primary ? 0.24f : 0.08f))) |
                    pointer_cursor | transition() | on(target::AppAct{window, static_cast<std::uint8_t>(i)});
        // (a tip only where it says more than the button: the key that does it)
        cells.push_back(it.keys.empty() ? std::move(live).build() : (std::move(live) | tooltip(it.label, it.keys)).build());
    }
    if (shown < items.size())
        cells.push_back(IconButton{.icon = Icon::more, .box = {28, 26}, .target = target::AppAct{window, kMenu}, .tip = "More"}.view(c));
    return (h_list(std::move(cells), kGap) | align(mayag::Align::center) | height(l.sp(38)) | pad(0, 10) | width(pct(100)) | clip |
            bg(face::bg_window))
        .build();
}

} // namespace eemacs::gui
