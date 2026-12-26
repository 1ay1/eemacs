#pragma once
// controls › Switch
//
// On or off: a track and a knob that slides. It is the look only; the row
// it sits in is what a click lands on (a switch row toggles wherever you
// click it), unless it is given a name of its own.

#include <string>

#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Switch {
    bool        on = false;
    std::string label;   ///< "": a part of a labelled row; else named as a button by this

    static constexpr float kWidth = 36, kHeight = 20;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
