#include <eemacs/gui/widgets/frame/window_tree/window/page/section_tabs/section_tabs.hpp>

#include <algorithm>

#include <eemacs/gui/face/face.hpp>

namespace eemacs::gui {

Node SectionTabs::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    // each tab's natural width; on a narrow column the padding gives way first
    float natural = 6;
    for (const auto& t : tabs) natural += l.advance(c, t, l.ui) + 32 + 2;
    const float tpad = natural <= width ? 16.0f : std::max(4.0f, 16.0f - (natural - width) / (2.0f * static_cast<float>(tabs.size())));
    std::vector<Node> segs;
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        const bool cur = static_cast<int>(i) == current;
        auto seg = h(text_owned(tabs[i]) | font(l.ui) | weight(cur ? mayag::FontWeight::semi_bold : mayag::FontWeight::regular) |
                     fg(cur ? face::fg_default : face::fg_dim) | ellipsis | shrink() | min_size(0, 0))
                   | height(30) | pad(0, tpad) | center | radius(l.radius) | shrink() | min_size(0, 0) |
                   role(mayag::a11y::Role::tab) | label(tabs[i]) |
                   on(target::PageTab{window, static_cast<std::uint8_t>(i)});
        segs.push_back(cur ? (std::move(seg) | bg(face::bg_window) | border(1, face::line_strong) | elevation(mayag::var::depth(2))).build()
                           : (std::move(seg) | pointer_cursor | hovered(bg(face::bg_hover))).build());
    }
    std::vector<Node> col;
    col.push_back((h(node((h_list(std::move(segs), 2) | pad(3) | radius(l.radius + 3) | shrink() | min_size(0, 0) |
                           bg(face::fade(face::fg_default, 0.06f)) | role(mayag::a11y::Role::list) |
                           label("Settings sections"))
                              .build()),
                     spacer())
                   | mayag::dsl::width(width) | pad(22, 0, 0, 0))
                      .build());
    if (!summary.empty())
        col.push_back((text_owned(summary) | font(l.ui_small) | fg(face::fg_faint) | mayag::dsl::width(width) | pad(8, 2, 0, 2))
                          .build());
    return v_list(std::move(col)).build();
}

} // namespace eemacs::gui
