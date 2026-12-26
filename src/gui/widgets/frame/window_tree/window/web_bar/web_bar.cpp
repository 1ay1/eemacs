#include <eemacs/gui/widgets/frame/window_tree/window/web_bar/web_bar.hpp>

#include <mayag/widget/icons.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/icon_button/icon_button.hpp>

namespace eemacs::gui {

Node WebBar::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;
    const auto button = [&](Icon i, Do what, std::string_view tip, std::string_view keys, bool can = true) {
        return IconButton{.icon = i, .box = {28, 26}, .target = target::PaneAct{window, what}, .tip = std::string(tip),
                          .keys = std::string(keys), .enabled = can}.view(c);
    };
    // the site stands out of its address: where one is matters more than the path
    const auto scheme = url.find("://");
    const std::size_t from = scheme == std::string::npos ? 0 : scheme + 3;
    const std::size_t to = std::min(url.find('/', from), url.size());
    const bool web = url.starts_with("http"), safe = url.starts_with("https:");
    const std::string site = web ? url.substr(from, to - from) : url, rest = web ? url.substr(to) : std::string();
    Node address = (h(node(icon(c, loading ? Icon::refresh : Icon::globe, 12, Rgb_(loading ? face::fg_accent : face::fg_faint))),
                      h(text_owned(url.empty() ? std::string("Search or enter an address") : site) | font(l.ui) |
                            fg(url.empty() ? face::fg_faint : face::fg_default),
                        text_owned(rest == "/" ? std::string() : rest) | font(l.ui) | fg(face::fg_faint) | ellipsis | shrink() | min_size(0, 0))
                          | gap(0) | shrink() | min_size(0, 0) | clip,
                      spacer(),
                      text_owned(std::string(loading ? "Loading\u2026" : web && !safe ? "Not encrypted" : "")) | font(l.ui_small) | fg(face::fg_faint))
                    | gap(8) | align(mayag::Align::center) | grow() | min_size(0, 0) | height(28) | pad(0, 12) | radius(corner(14)) | clip |
                    bg(face::fade(face::fg_default, 0.06f)) | hovered(bg(face::fade(face::fg_default, 0.10f))) |
                    border(1, loading ? face::fade(face::fg_accent, 0.6f) : face::line_border) | transition() |
                    mayag::dsl::cursor(mayag::CursorShape::text) | on(target::PaneAct{window, Do::web_address}) |
                    tooltip("Go to an address, or search the web", "Ctrl+L") | role(mayag::a11y::Role::button) | label("Address: " + url))
                       .build();
    return (h(node(button(Icon::chevron_left, Do::web_back, "Back", "Alt+Left", back)),
              node(button(Icon::chevron_right, Do::web_forward, "Forward", "Alt+Right", forward)),
              node(button(Icon::refresh, Do::web_reload, "Reload", "F5")), node(std::move(address)),
              node(button(Icon::eye, Do::web_reader, "Only the text, or the whole page", "")),
              node(button(Icon::external, Do::web_outside, "Open in the system's browser", "")),
              node(button(Icon::more, Do::web_more, "More", "")))
            | gap(4) | align(mayag::Align::center) | height(40) | pad(0, 10) | width(pct(100)) | bg(face::bg_window))
        .build();
}

} // namespace eemacs::gui
