#pragma once
// Frame › Popup › Tooltip
//
// help-echo / eldoc-box: a small card with an optional title line (a
// signature, a key) over wrapped body text.

#include <optional>
#include <string>
#include <vector>

#include "../../../core/look.hpp"
#include "../../../core/widget.hpp"

namespace eemacs::gui {

struct Tooltip {
    Look                       look{};
    std::optional<std::string> title;
    std::vector<std::string>   body;
    float                      max_width = 380;

    [[nodiscard]] Node view(const Ctx& c) const;
};

} // namespace eemacs::gui
