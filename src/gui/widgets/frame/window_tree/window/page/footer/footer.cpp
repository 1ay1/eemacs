#include <eemacs/gui/widgets/frame/window_tree/window/page/footer/footer.hpp>

#include <eemacs/gui/face/face.hpp>
#include <eemacs/gui/widgets/controls/pill/pill.hpp>

namespace eemacs::gui {

Node PageFooter::view(const Ctx& c) const {
    using namespace mayag::dsl;
    const Look& l = look;
    std::vector<Node> line;
    line.push_back((text_owned(text) | font(l.ui) | fg(face::fg_faint)).build());
    if (action && !link.empty())
        line.push_back(Link{.look = l, .text = link + "  \u2192",
                            .target = target::PageAction{window, static_cast<std::uint8_t>(*action)}, .label = link}.view(c));
    return (v(h(box() | height(1) | mayag::dsl::width(width) | bg(face::line_border)) | pad(30, 0, 14, 0),
              h_list(std::move(line), 4) | align(mayag::Align::center)))
        .build();
}

} // namespace eemacs::gui
