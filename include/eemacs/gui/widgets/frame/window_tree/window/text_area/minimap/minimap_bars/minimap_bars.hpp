#pragma once
// frame › window_tree › window › text_area › minimap › MinimapBars
//
// The minimap's picture of some lines: a small bar for each word, in its
// colour. One node however many bars there are (thousands), drawn in one
// call and scaled to the room it is given.

#include <memory>
#include <vector>

#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct MinimapBars {
    struct Bars {
        std::vector<mayag::DrawList::RectFill> bars;
        float w = 0, h = 0;   ///< the size they were laid out in
    };
    std::shared_ptr<const Bars> data;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
