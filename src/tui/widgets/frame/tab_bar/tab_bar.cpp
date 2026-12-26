#include <eemacs/tui/widgets/frame/tab_bar/tab_bar.hpp>

#include <string>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

Element TabBar::view() const {
    using namespace maya::dsl;
    std::vector<Element> kids;
    for (std::size_t k = 0; k < tabs.size(); ++k) {
        const auto i = static_cast<std::uint8_t>(k);
        const bool cur = static_cast<int>(k) == current;
        const bool hot = ix.hot(target::Tab{i});
        const bool close_hot = ix.hot(target::TabClose{i});
        const Face f = cur ? Face::tab_bar_tab : hot || close_hot ? Face::tab_bar_tab_hot
                                                                  : Face::tab_bar_tab_inactive;
        const maya::Style b = style(f);
        Runs body(b);
        body.add(" ").add(std::to_string(k + 1), b + Face::tab_bar_index).add(" ");
        body.add(tabs[k], cur ? b.with_bold() : b).add(" ");
        Runs close(b);
        close.add(glyph::close, close_hot ? b + Face::tab_bar_close_hot : b + Face::tab_bar_close).add(" ");
        kids.push_back(chip(std::move(body), target::Tab{i}));
        kids.push_back(chip(std::move(close), target::TabClose{i}));
        kids.push_back(chip(Runs().add(" ")));
    }
    {
        const bool hot = ix.hot(target::TabNew{});
        Runs r(style(hot ? Face::tab_bar_tab_hot : Face::tab_bar));
        r.add(" + ");
        kids.push_back(chip(std::move(r), target::TabNew{}));
    }
    kids.push_back(spacer());
    return (h(std::move(kids)) | bgc(bg_of(Face::tab_bar)) | height(1)).build();
}

} // namespace eemacs::tui
