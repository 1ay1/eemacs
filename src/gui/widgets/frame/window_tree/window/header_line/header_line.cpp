#include <eemacs/gui/widgets/frame/window_tree/window/header_line/header_line.hpp>
#include <eemacs/gui/widgets/controls/badge/badge.hpp>
#include <eemacs/gui/widgets/controls/chip/chip.hpp>

#include <mayag/widget/file_icon.hpp>
#include <mayag/widget/icons.hpp>

#include <eemacs/gui/core/sheet.hpp>
#include <eemacs/gui/core/target.hpp>

namespace eemacs::gui {

Node HeaderLine::view(const Ctx& c) const {
    using namespace mayag::dsl;
    using mayag::pct;
    using Rgb_ = mayag::Color<mayag::Srgb>;
    const Look& l = look;

    // Measure every crumb, then collapse the outermost directories into "…"
    // until the trail fits the window (the leaf and symbol stay).
    constexpr float kPad = 10, kChevron = 13, kIcon = 11 * 1.35f + 5;   // file_icon box + gap
    const auto w_of = [&](std::string_view s, bool bold_) {
        return l.advance(c, s, l.ui_small) * (bold_ ? 1.05f : 1.0f) + kPad + 1;
    };
    const float leaf_w = kIcon + w_of(file, true);
    const float sym_w = symbol ? kChevron + 16 + w_of(*symbol, false) : 0;
    float dirs_w = 0;
    for (const auto& d : dirs) dirs_w += w_of(d, false) + kChevron;
    std::size_t skip = 0;
    const float budget = avail - 16 - 24;   // bar padding + the "…" crumb
    while (skip < dirs.size() && leaf_w + sym_w + dirs_w > budget) {
        dirs_w -= w_of(dirs[skip], false) + kChevron;
        ++skip;
    }

    std::vector<Node> kids;
    std::uint8_t i = static_cast<std::uint8_t>(skip);
    const auto crumb = [&](Node content, std::string_view tip) {
        kids.push_back(Chip{.look = l, .target = target::HeaderCrumb{window, i++}, .tip = std::string(tip), .pad_x = kPad / 2,
                            .pad_y = 2}.view(c, std::move(content)));
    };
    const auto chevron = [&] { kids.push_back(icon(c, Icon::chevron_right, 11, Rgb_(face::fg_faint))); };
    if (skip > 0) {
        kids.push_back((text<"\u2026"> | font(l.ui_small) | fg(face::fg_faint) | pad(0, 4)).build());
        chevron();
    }
    for (std::size_t k = skip; k < dirs.size(); ++k) {
        crumb((text_owned(dirs[k]) | font(l.ui_small) | fg(face::fg_dim)).build(),
              l.plain ? "Click to browse this folder" : "mouse-1: dired");
        chevron();
    }
    crumb((h(node(file_icon(c.theme, file, 11).build()),
             text_owned(file) | font(l.ui_small) | semibold | fg(active ? face::fg_default : face::fg_dim))
           | gap(5) | align(mayag::Align::center)).build(),
          l.plain ? "Click to jump to a function in this file" : "mouse-1: imenu");
    if (symbol && leaf_w + sym_w <= budget) {
        chevron();
        crumb(IconText{.look = l, .icon = Icon::outline, .text = *symbol, .ink = face::fl_function, .glyph = 11}.view(c),
              l.plain ? "The function you're in \u2014 click to jump elsewhere" : "Current definition \u2014 mouse-1: imenu");
    }
    return (h_list(std::move(kids), 1) | height(l.header_h) | width(pct(100)) | pad(0, 8) |
            align(mayag::Align::center) | bg(active ? face::bg_window : face::bg_window_dim) |
            role(mayag::a11y::Role::group) | label("breadcrumbs"))
        .build();
}

} // namespace eemacs::gui
