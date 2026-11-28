#include <eemacs/tui/frame/popup/tooltip/tooltip.hpp>

#include <algorithm>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

Extent Tooltip::extent() const noexcept {
    int w = title ? width_of(*title) : 0;
    for (const auto& l : body) w = std::max(w, width_of(l));
    w = std::min(w, max_width - 4);
    const int h = static_cast<int>(body.size()) + (title ? 1 : 0) + (title && !body.empty() ? 1 : 0);
    return {w + 4, h + 2};
}

Element Tooltip::view() const {
    using namespace maya::dsl;
    const Extent e = extent();
    const int inner = e.w - 4;
    const maya::Style bg = style(Face::popup);
    std::vector<Element> lines;
    if (title) {
        lines.push_back(Runs(bg).pad(1).add(ellipsize(*title, inner), bg + title_face).pad_to(inner + 2).element());
        if (!body.empty()) {
            std::string rule;
            for (int c = 0; c < inner + 2; ++c) rule += "\u2500";
            lines.push_back(Runs(bg + Face::popup_border).add(rule).element());
        }
    }
    for (const auto& l : body)
        lines.push_back(Runs(bg).pad(1).add(ellipsize(l, inner)).pad_to(inner + 2).element());
    return (maya::detail::vstack()
                .border(maya::BorderStyle::Round, fg_of(Face::popup_border))
                .bg(bg_of(Face::popup))(std::move(lines)) |
            region(target::Tooltip{}))
        .build();
}

} // namespace eemacs::tui
