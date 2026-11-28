#include <eemacs/ui/frame/window_tree/window/header_line/header_line.hpp>

#include <maya/dsl.hpp>

#include <eemacs/ui/core/glyphs.hpp>
#include <eemacs/ui/core/icons.hpp>
#include <eemacs/ui/core/chip.hpp>
#include <eemacs/ui/core/runs.hpp>
#include <eemacs/ui/input/target.hpp>

namespace eemacs::ui {

Element HeaderLine::view() const {
    using namespace maya::dsl;
    std::vector<Element> kids;
    const auto sep = [&] {
        Runs r;
        r.add(" ").add(glyph::chevron, Face::header_line).add(" ");
        kids.push_back(chip(std::move(r)));
    };
    const auto crumb = [&](std::uint8_t i, Runs r) {
        kids.push_back(chip(std::move(r), target::HeaderCrumb{window, i}));
    };

    std::uint8_t i = 0;
    kids.push_back(chip(Runs().pad(1)));
    for (const auto& d : dirs) {
        const bool hot = ix.hot(target::HeaderCrumb{window, i});
        Runs r;
        r.add(d, hot ? Face::header_line_hot : Face::header_line_crumb);
        crumb(i++, std::move(r));
        sep();
    }
    {
        const bool hot = ix.hot(target::HeaderCrumb{window, i});
        const Icon ic = icon_for(file);
        Runs r;
        r.add(ic.glyph, active ? ic.face : Face::header_line).add(" ");
        r.add(file, hot ? Face::header_line_hot : active ? Face::header_line_leaf : Face::header_line);
        crumb(i++, std::move(r));
    }
    if (symbol) {
        sep();
        const bool hot = ix.hot(target::HeaderCrumb{window, i});
        Runs r;
        r.add(glyph::lisp_fn, Face::font_lock_function).add(" ");
        r.add(*symbol, hot ? Face::header_line_hot : Face::font_lock_function);
        crumb(i++, std::move(r));
    }
    kids.push_back(spacer());
    return (h(std::move(kids)) | height(1) | overflow(maya::Overflow::Hidden)).build();
}

} // namespace eemacs::ui
