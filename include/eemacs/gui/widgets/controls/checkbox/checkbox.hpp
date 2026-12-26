#pragma once
// controls › Checkbox
//
// A tick box with three answers: empty, ticked, some of it (a folder whose
// files are partly chosen). It is its own button when given a target.

#include <optional>
#include <string>

#include <eemacs/gui/core/target.hpp>
#include <eemacs/gui/core/widget.hpp>

namespace eemacs::gui {

struct Checkbox {
    enum class State : unsigned char { empty, ticked, partly };

    State                 state = State::empty;
    std::optional<Target> target;
    std::string           tip;
    std::string           label = "tick";

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
