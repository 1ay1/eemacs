#include <eemacs/tui/widgets/frame/window_tree/window/tab_line/tab_line.hpp>

#include <maya/dsl.hpp>

#include <eemacs/tui/core/glyphs.hpp>
#include <eemacs/tui/core/icons.hpp>
#include <eemacs/tui/core/chip.hpp>
#include <eemacs/tui/core/runs.hpp>
#include <eemacs/tui/input/target.hpp>

namespace eemacs::tui {

Element TabLine::view() const {
    using namespace maya::dsl;
    std::vector<Element> kids;
    for (std::size_t k = 0; k < tabs.size(); ++k) {
        const auto i = static_cast<std::uint8_t>(k);
        const auto& tab = tabs[k];
        const bool cur = static_cast<int>(k) == current;
        const bool hot = ix.hot(target::BufferTab{window, i});
        const bool close_hot = ix.hot(target::BufferTabClose{window, i});
        const Face bg = cur ? Face::tab_line_tab : hot || close_hot ? Face::tab_line_tab_hot
                                                                    : Face::tab_line_tab_inactive;
        const maya::Style b = style(bg);

        Runs body(b);
        body.add(cur && active ? glyph::left_half : " ", b + Face::tab_line_accent);
        const Icon ic = icon_for(tab.name);
        body.pad(1).add(ic.glyph, cur ? b + ic.face : b).pad(1);
        body.add(tab.label.empty() ? tab.name : tab.label, cur ? b.with_bold() : b);
        body.pad(1);

        Runs close(b);
        if (tab.modified && !close_hot && !hot)
            close.add(glyph::modified, b + Face::tab_line_modified);
        else if (cur || hot || close_hot)
            close.add(glyph::close, close_hot ? b + Face::tab_bar_close_hot : b + Face::tab_bar_close);
        else
            close.pad(1);
        close.pad(1);

        kids.push_back(chip(std::move(body), target::BufferTab{window, i}));
        kids.push_back(chip(std::move(close), target::BufferTabClose{window, i}));
    }
    kids.push_back(spacer());
    using Offer = eemacs::core::BufferView::Offer;
    if (preview == Offer::none)
        return (h(std::move(kids)) | bgc(bg_of(Face::tab_line)) | height(1) | overflow(maya::Overflow::Hidden)).build();
    // the tabs give way to the button: it is always in sight
    const bool open = preview == Offer::shown;
    const maya::Style s = style(ix.hot(target::PreviewButton{window}) ? Face::tab_line_tab_hot : Face::tab_line_tab);
    Runs r(s);
    r.pad(1).add(preview == Offer::text ? glyph::file : glyph::eye, s + Face::tab_line_accent);
    r.pad(1).add(preview == Offer::text ? "Text" : "Preview", open ? s + Face::tab_line_accent : s).pad(1);
    Element tabs_part = maya::detail::box().direction(maya::FlexDirection::Row).grow(1.f).shrink(1.f).basis(maya::Dimension::fixed(0))
                            .min_width(maya::Dimension::fixed(0)).overflow(maya::Overflow::Hidden)(std::move(kids));
    std::vector<Element> bar;
    bar.push_back(std::move(tabs_part));
    bar.push_back(chip(std::move(r), target::PreviewButton{window}));
    return maya::detail::box().direction(maya::FlexDirection::Row).width(maya::Dimension::percent(100)).height(maya::Dimension::fixed(1))
        .bg(bg_of(Face::tab_line)).overflow(maya::Overflow::Hidden)(std::move(bar));
}

} // namespace eemacs::tui
