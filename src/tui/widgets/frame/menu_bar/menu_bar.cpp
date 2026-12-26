#include <eemacs/tui/widgets/frame/menu_bar/menu_bar.hpp>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>

namespace eemacs::tui {

Element MenuBar::view() const {
    using namespace maya::dsl;
    std::vector<Element> kids;
    {
        Runs logo;
        logo.add(" ").add(glyph::emacs, Face::menu_bar_logo).add(" ");
        kids.push_back(chip(std::move(logo)));
    }
    for (std::size_t i = 0; i < titles.size(); ++i) {
        const MenuId id{static_cast<std::uint8_t>(i)};
        const Target t = target::MenuTitle{id};
        const Face f = open == id ? Face::menu_bar_open : ix.hot(t) ? Face::menu_bar_hot : Face::menu_bar;
        Runs r(style(f));
        r.add(" ").add(titles[i]).add(" ");
        kids.push_back(chip(std::move(r), t));
    }
    kids.push_back(spacer());
    if (!status.empty()) {
        Runs r;
        r.add(status, Face::mode_line_dim).add(" ");
        kids.push_back(chip(std::move(r)));
    }
    return (h(std::move(kids)) | bgc(bg_of(Face::menu_bar)) | height(1)).build();
}

} // namespace eemacs::tui
